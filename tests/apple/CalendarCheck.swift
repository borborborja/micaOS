import AppKit
import WebKit

private struct FixturePhone:AgendaProvider {
    var permitted:Bool {true}
    func calendars()async throws->[AgendaCalendar] {[]}
    func read(_ ids:Set<String>,locations:Bool)async throws->DayAgenda {
        precondition(ids==["family"])
        let now=Date(),future=now.addingTimeInterval(7*86400)
        let visit=Appointment(future,future.addingTimeInterval(3600),false,"Dinar de família",locations ? "Casa":"",now:now,expanded:true,source:"Personal")!
        return DayAgenda([visit],at:now)
    }
}
@MainActor private final class CalendarPeer:AgendaLink {
    let peer:UUID?=UUID()
    let extendedCalendar=true
    var received=[[String]]()
    func sendCalendar(_ batch:[String],confirm:@escaping (Bool)->Void) {received.append(batch);confirm(true)}
    func flushCalendar(clear:Bool){}
}
@main @MainActor private struct CalendarCheck {
    static func main()async {
        do{try await run()}
        catch{print("Apple calendar failed ·",error);exit(1)}
    }
    static func run()async throws{
        NSApplication.shared.setActivationPolicy(.prohibited)
        let instant=Date()
        let busy=(0..<600).map{n -> Appointment in
            let time=instant.addingTimeInterval(Double(3600*n))
            return Appointment(time,time.addingTimeInterval(1800),false,"Cita \(n)","",now:instant,expanded:true)!
        }
        let dense=DayAgenda(busy,at:instant)
        precondition(dense.range.count==96 && dense.preview.count==512 && dense.partial && dense.previewPartial)
        precondition(dense.commands(1,full:true).count==98)
        let domain="cat.micaos.test."+UUID().uuidString
        let prefs=UserDefaults(suiteName:domain)!
        defer {prefs.removePersistentDomain(forName:domain)}
        let peer=CalendarPeer()
        let agenda=AgendaSync(peer,provider:FixturePhone(),prefs:prefs)
        agenda.configure(["family"],place:false,automatic:false)
        let page=agenda.page
        var secret="",requests=[String]()
        page.vault.readKey={_ in secret};page.vault.storeKey={value,_ in secret=value}
        let f=DateFormatter()
        f.calendar=Calendar(identifier:.gregorian);f.locale=Locale(identifier:"en_US_POSIX")
        f.timeZone=TimeZone(secondsFromGMT:0);f.dateFormat="yyyyMMdd'T'HHmmss'Z'"
        let start=f.string(from:Date().addingTimeInterval(5*86400))
        page.transport={ r in
            precondition(r.url?.host=="calendari.invalid")
            let method=r.httpMethod!
            requests.append(method)
            if method=="REPORT" {
                precondition(r.value(forHTTPHeaderField:"Depth")=="1")
                precondition(String(decoding:r.httpBody!,as:UTF8.self).contains("c:time-range"))
            }
            if method != "GET" {
                precondition(r.value(forHTTPHeaderField:"Authorization")=="Basic "+Data("demo:fixture".utf8).base64EncodedString())
            }
            let title=method=="REPORT" ? "Visita":"Excursió"
            let data=["BEGIN:VCALENDAR","VERSION:2.0","BEGIN:VEVENT","UID:"+title,"DTSTART:"+start,
                       "DURATION:PT1H","RRULE:FREQ=WEEKLY;COUNT=4","SUMMARY:"+title,"LOCATION:Plaça",
                       "ATTENDEE:mailto:hidden@example.invalid","END:VEVENT","END:VCALENDAR"].joined(separator:"\r\n")
            if method=="GET" {return ["status":200,"body":data]}
            let props=method=="REPORT" ? "<c:calendar-data><![CDATA["+data+"]]></c:calendar-data>":
                "<d:displayname>Feina</d:displayname><d:resourcetype><c:calendar/></d:resourcetype>"
            let xml="<d:multistatus xmlns:d='DAV:' xmlns:c='urn:ietf:params:xml:ns:caldav'><d:response>" +
                "<d:href>/dav/</d:href><d:propstat><d:prop>"+props+"</d:prop><d:status>HTTP/1.1 200 OK</d:status>" +
                "</d:propstat></d:response></d:multistatus>"
            return ["status":207,"body":xml]
        }
        let html=try String(contentsOfFile:"build/apple/Calendari.html",encoding:.utf8)
        let web=page.browser(html:html)
        let rect=NSRect(x:0,y:0,width:398,height:900)
        let window=NSWindow(contentRect:rect,styleMask:[.borderless],backing:.buffered,defer:false)
        window.isReleasedWhenClosed=false;window.contentView=web;web.frame=rect
        defer{agenda.retire();page.dispose();window.close()}
        func call(_ code:String)async throws->Bool {
            try await web.evaluateJavaScript("(()=>{const $=n=>document.getElementById('mc'+n);return Boolean("+code+")})()") as? Bool ?? false
        }
        func preview(_ name:String,_ position:String)async throws {
            guard ProcessInfo.processInfo.environment["MICA_APPLE_PREVIEWS"]=="1" else {return}
            _=try await call(position)
            // An off-screen WKWebView may pause the tab colour transition.
            _=try await call("document.getAnimations().map(a=>a.finish())")
            try await Task.sleep(for:.milliseconds(360))
            let config=WKSnapshotConfiguration()
            config.afterScreenUpdates=true
            let sample=try await web.takeSnapshot(configuration:config)
            guard let raw=sample.tiffRepresentation,let bitmap=NSBitmapImageRep(data:raw),
                  let data=bitmap.representation(using:.png,properties:[:]) else {throw PocketError("Captura no disponible.")}
            let output=URL(fileURLWithPath:"build/previews")
            try FileManager.default.createDirectory(at:output,withIntermediateDirectories:true)
            try data.write(to:output.appendingPathComponent("pocket-calendar-"+name+".png"))
        }
        func until(_ code:String)async throws {
            for _ in 0..<230 {
                if try await call(code){return}
                try await Task.sleep(for:.milliseconds(45))
            }
            let text=try? await web.evaluateJavaScript("['Status','Sources','SyncText'].map(n=>document.getElementById('mc'+n)?.textContent)")
            print("Timed out",code,text ?? "",requests)
            throw PocketError("No s’ha pogut completar la prova del calendari.")
        }
        try await until("$('Sources')?.textContent.includes('1 seleccionat') && !$('Add').disabled")
        _=try await call("($('Add').click(),$('URL').value='webcal://calendari.invalid/secret.ics',$('Name').value='Esport',$('Save').click())")
        try await until("$('Sources').textContent.includes('Esport') && !$('Add').disabled")
        _=try await call("($('Add').click(),$('Kind').value='dav',$('Kind').onchange(),$('URL').value='https://calendari.invalid/dav/',$('Login').value='demo',$('Password').value='fixture',$('Discover').click())")
        try await until("$('Name').value==='Feina' && !$('Save').disabled")
        _=try await call("$('Save').click()")
        try await until("$('Sources').textContent.includes('Feina') && !$('Sync').disabled")
        _=try await call("document.querySelector('[data-mc-view=list]').click()")
        try await until("['Dinar de família','Visita','Excursió','Personal'].every(t=>$('Events').textContent.includes(t))")
        try await until("document.documentElement.scrollWidth<=innerWidth")
        try await preview("events","window.scrollTo(0,0)")
        _=try await call("$('Sync').click()")
        try await until("$('SyncText').textContent.includes('9 cites')")
        try await preview("subscriptions","$('Manage').click()")
        precondition(peer.received.count==1 && peer.received[0][0].hasPrefix("C*1,9,0,"))
        let text=peer.received[0].joined()
        precondition(text.contains("Excursió") && text.contains("Visita") && text.contains("Dinar de família"))
        precondition(!text.contains("Plaça") && !text.contains("Personal") && !text.contains("hidden") && !text.contains("secret.ics"))
        precondition(requests==["GET","PROPFIND","REPORT"] && agenda.subscribed)
        let value=try page.vault.load()
        precondition(value.count==2 && !secret.isEmpty && value[1]["password"] as? String=="fixture")
        let bytes=prefs.data(forKey:"calendarSources")!
        precondition(bytes.range(of:Data("secret.ics".utf8))==nil && bytes.range(of:Data("fixture".utf8))==nil)
        page.close()
        agenda.configure([],place:true,automatic:true,minutes:15)
        for _ in 0..<160 {
            if peer.received.count>=2 {break}
            try await Task.sleep(for:.milliseconds(40))
        }
        precondition(peer.received.count==2 && peer.received[1][0].hasPrefix("C*2,8,15,"))
        precondition(peer.received[1].joined().contains("Plaça") && !peer.received[1].joined().contains("família"))
        try page.vault.save([])
        precondition(!agenda.subscribed && secret.isEmpty && prefs.object(forKey:"calendarSources")==nil)
        for url in ["http://test.invalid","https://user:pass@test.invalid","file:///tmp/ics","https://test.invalid#x"]{
            precondition((try? CalendarTransport.address(url))==nil)
        }
        print("Apple · calendar WKWebView, recurrence Worker, iCal, DAV requests, encrypted store and phone/remote merge OK")
    }
}
