import CryptoKit
import Foundation
import SwiftUI
import WebKit

// Neither WebView has general network access. The calendar remains read-only.
// Tasques has a separate, conditional PUT for individual VTODO resources.
enum CalendarTransport {
    private static let ns = #" xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav""#
    static func address(_ raw:String)throws->URL {
        guard raw.utf8.count<=2048,!raw.contains("\\"),let url=URL(string:raw,encodingInvalidCharacters:false),
              url.scheme=="https",let host=url.host,!host.isEmpty,url.user==nil,url.password==nil,
              url.fragment==nil,(1...65535).contains(url.port ?? 443) else {
            throw PocketError("Cal una adreça HTTPS sense credencials ni fragments.")
        }
        return url
    }
    static func request(_ data:[String:Any],tasks:Bool=false)throws->URLRequest {
        let invalid=PocketError("Revisa la configuració de la subscripció.")
        let allowed=tasks ? ["discover","list","todos","putTodo"]:["ics","discover","list","report"]
        guard let raw=data["url"] as? String,let op=data["op"] as? String,allowed.contains(op),
              let user=data["login"] as? String,let password=data["password"] as? String,
              user.isEmpty==password.isEmpty,!user.contains(":"),user.count<=320,password.count<=512,
              (user+password).rangeOfCharacter(from:.controlCharacters)==nil else {throw invalid}
        var request=URLRequest(url:try address(raw),cachePolicy:.reloadIgnoringLocalCacheData,timeoutInterval:12)
        request.setValue("no-store",forHTTPHeaderField:"Cache-Control")
        request.setValue("identity",forHTTPHeaderField:"Accept-Encoding")
        request.setValue(op=="ics" ? "text/calendar, */*":"application/xml, text/xml",forHTTPHeaderField:"Accept")
        if !user.isEmpty {
            request.setValue("Basic "+Data((user+":"+password).utf8).base64EncodedString(),forHTTPHeaderField:"Authorization")
        }
        if op=="todos" || op=="putTodo" {
            guard raw.hasSuffix("/"),request.url?.query==nil else {throw invalid}
        }
        if op=="putTodo" {
            guard data["confirm"] as? Bool==true,let name=data["member"] as? String,
                  name.range(of:#"\A[a-zA-Z0-9._~-]{1,180}\.ics\z"#,options:.regularExpression) != nil,
                  let tag=data["etag"] as? String,let body=data["body"] as? String,body.utf8.count<=24576,
                  !body.contains("\0"),body.hasPrefix("BEGIN:VCALENDAR\r\n"),body.hasSuffix("END:VCALENDAR\r\n")
            else {throw invalid}
            let lines=body.replacingOccurrences(of:"\r\n ",with:"").replacingOccurrences(of:"\r\n\t",with:"")
                .uppercased().components(separatedBy:.newlines)
            guard lines.filter({$0.hasPrefix("BEGIN:") || $0.hasPrefix("END:")}) ==
                    ["BEGIN:VCALENDAR","BEGIN:VTODO","END:VTODO","END:VCALENDAR"],
                  !lines.contains(where:{$0.range(of:"^(METHOD|ATTENDEE|ORGANIZER|RRULE|RDATE|EXRULE|EXDATE|DURATION|RECURRENCE-ID)[:;]",options:.regularExpression) != nil})
            else {throw invalid}
            if tag=="*" && name.range(of:#"\Amica-[a-f0-9]{16}\.ics\z"#,options:.regularExpression) != nil {
                request.setValue("*",forHTTPHeaderField:"If-None-Match")
            } else if tag.range(of:#"\A"[!#-\x5b\x5d-\x7e]{1,160}"\z"#,options:.regularExpression) != nil {
                request.setValue(tag,forHTTPHeaderField:"If-Match")
            } else {throw invalid}
            request.url=try address(raw+name)
            request.httpMethod="PUT"
            request.setValue("text/calendar; charset=utf-8",forHTTPHeaderField:"Content-Type")
            request.httpBody=Data(body.utf8)
        } else if op != "ics" {
            request.setValue(op=="discover" ? "0":"1",forHTTPHeaderField:"Depth")
            request.setValue("application/xml; charset=utf-8",forHTTPHeaderField:"Content-Type")
            request.httpMethod=(op=="report" || op=="todos") ? "REPORT":"PROPFIND"
            let xml:String
            if op=="todos" {
                xml="<c:calendar-query\(ns)><d:prop><d:getetag/><c:calendar-data/></d:prop><c:filter>" +
                    "<c:comp-filter name=\"VCALENDAR\"><c:comp-filter name=\"VTODO\"/>" +
                    "</c:comp-filter></c:filter></c:calendar-query>"
            } else if op=="report" {
                guard let start=data["start"] as? String,let end=data["end"] as? String,start<end,
                      [start,end].allSatisfy({$0.range(of:"^20[0-9]{6}T[0-9]{6}Z$",options:.regularExpression) != nil})
                    else {throw invalid}
                xml="<c:calendar-query\(ns)><d:prop><d:getetag/><c:calendar-data/></d:prop><c:filter>" +
                    "<c:comp-filter name=\"VCALENDAR\"><c:comp-filter name=\"VEVENT\">" +
                    "<c:time-range start=\"\(start)\" end=\"\(end)\"/></c:comp-filter></c:comp-filter></c:filter></c:calendar-query>"
            } else {
                xml="<d:propfind\(ns)><d:prop><d:resourcetype/><d:displayname/><d:current-user-principal/>" +
                    "<c:calendar-home-set/><c:supported-calendar-component-set/></d:prop></d:propfind>"
            }
            request.httpBody=Data(xml.utf8)
        }
        return request
    }
    static func send(_ request:URLRequest) async throws->[String:Any] {
        let config=URLSessionConfiguration.ephemeral
        config.urlCache=nil;config.httpCookieStorage=nil;config.urlCredentialStorage=nil
        config.httpShouldSetCookies=false;config.timeoutIntervalForResource=22
        let session=URLSession(configuration:config,delegate:NoRedirect(),delegateQueue:nil)
        defer {session.invalidateAndCancel()}
        let (bytes,response)=try await session.bytes(for:request)
        guard let http=response as? HTTPURLResponse else {throw PocketError("Resposta no vàlida.")}
        let code=http.statusCode
        if request.httpMethod=="PUT" {return ["status":code]}
        if [301,302,303,307,308].contains(code) {
            return ["status":code,"location":http.value(forHTTPHeaderField:"Location") ?? ""]
        }
        if code != 200 && code != 207 {return ["status":code]}
        let limit=2*1024*1024
        guard http.expectedContentLength<=limit else {throw PocketError("El calendari supera el límit de 2 MiB.")}
        var data=Data()
        for try await byte in bytes {
            guard data.count<limit else {throw PocketError("El calendari supera el límit de 2 MiB.")}
            data.append(byte)
        }
        guard let body=String(data:data,encoding:.utf8) else {throw PocketError("Codificació no admesa.")}
        return ["status":code,"body":body]
    }
}

// Keep a single random key in the device-only Keychain, not entire feeds.
// The local authenticated envelope contains source settings, never events.
struct CalendarVault {
    let prefs:UserDefaults
    var readKey:(String)throws->String=Secret.fetch
    var storeKey:(String,String)throws->Void=Secret.store
    private let account="mica-calendar-1",entry="calendarSources"
    private func key(create:Bool)throws->SymmetricKey {
        let encoded=try readKey(account)
        if encoded.isEmpty && create {
            let key=SymmetricKey(size:.bits256)
            try storeKey(key.withUnsafeBytes{Data($0).base64EncodedString()},account)
            return key
        }
        guard let data=Data(base64Encoded:encoded),data.count==32 else {throw PocketError("Clauer no disponible.")}
        return SymmetricKey(data:data)
    }
    func load() throws->[[String:Any]] {
        guard let saved=prefs.data(forKey:entry) else {return []}
        let plain=try AES.GCM.open(AES.GCM.SealedBox(combined:saved),using:key(create:false),authenticating:Data(account.utf8))
        guard let list=try JSONSerialization.jsonObject(with:plain) as? [[String:Any]],list.count<=8
            else {throw PocketError("No s’han pogut llegir les subscripcions.")}
        return list
    }
    func save(_ items:[[String:Any]])throws {
        let invalid=PocketError("No s’ha pogut desar la subscripció.")
        guard items.count<=8 else {throw invalid}
        for item in items {_=try CalendarTransport.address(item["url"] as? String ?? "")}
        if items.isEmpty {
            prefs.removeObject(forKey:entry);prefs.removeObject(forKey:"calendarEnabled")
            try storeKey("",account)
            return
        }
        let plain=try JSONSerialization.data(withJSONObject:items)
        guard plain.count<128*1024,
              let sealed=try AES.GCM.seal(plain,using:key(create:true),authenticating:Data(account.utf8)).combined else {throw invalid}
        prefs.set(sealed,forKey:entry)
        prefs.set(items.contains{($0["enabled"] as? Bool)==true},forKey:"calendarEnabled")
    }
}
@MainActor private final class CalendarMessages:NSObject,WKScriptMessageHandler {
    weak var owner:CalendarPage?
    func userContentController(_ content:WKUserContentController,didReceive message:WKScriptMessage){
        owner?.receive(message)
    }
}

@MainActor final class CalendarPage:NSObject,ObservableObject,WKNavigationDelegate {
    private weak var sync:AgendaSync?
    var vault:CalendarVault
    var transport:(URLRequest) async throws->[String:Any]=CalendarTransport.send
    private var web:WKWebView?
    private var opened=false,ready=false,visible=false,failed=false
    private var presentedPeer:UUID?
    private var ticket=0
    private var waiter:CheckedContinuation<[String:Any],Error>?
    private var timeout:Task<Void,Never>?
    private var pending:Int?
    @Published var prompt:String?
    @Published var failure=""
    init(_ sync:AgendaSync,prefs:UserDefaults){
        self.sync=sync;vault=CalendarVault(prefs:prefs)
    }
    func browser(html:String?=nil,present:Bool=true)->WKWebView {
        if present {visible=true;presentedPeer=sync?.peer}
        if let web {
            if ready && present {js("micaCalendarPreview()")}
            return web
        }
        let config=WKWebViewConfiguration(),route=CalendarMessages()
        route.owner=self
        config.websiteDataStore = .nonPersistent()
        config.preferences.javaScriptCanOpenWindowsAutomatically=false
        config.userContentController.add(route,name:"calendar")
        let view=WKWebView(frame:.zero,configuration:config)
        view.navigationDelegate=self
        #if os(iOS)
        view.isOpaque=false
        view.scrollView.contentInsetAdjustmentBehavior = .never
        #endif
        web=view;opened=false;ready=false;failed=false
        guard let source=html ?? Bundle.main.url(forResource:"Calendari",withExtension:"html")
            .flatMap({try? String(contentsOf:$0,encoding:.utf8)}) else {
            failed=true
            Task { @MainActor in self.failure="No s’ha trobat Calendari al paquet de Mica Pocket." }
            return view
        }
        view.loadHTMLString(source,baseURL:nil)
        return view
    }
    func close(){
        if pending != nil {answer(false)}
        visible=false;presentedPeer=nil
        if ready {js("micaCalendarConceal()")}
        if (sync?.subscribed != true && waiter==nil) || failed {dispose()}
    }
    func dispose(){
        finish(nil)
        web?.configuration.userContentController.removeScriptMessageHandler(forName:"calendar")
        web?.stopLoading();web?.navigationDelegate=nil;web=nil
        ready=false;failed=false;opened=false
    }
    func webView(_ view:WKWebView,decidePolicyFor action:WKNavigationAction,
                 decisionHandler:@escaping @MainActor (WKNavigationActionPolicy)->Void) {
        let initial=view===web && !opened && action.targetFrame?.isMainFrame==true &&
            action.navigationType == .other && action.request.url?.absoluteString=="about:blank"
        if initial {opened=true}
        decisionHandler(initial ? .allow:.cancel)
    }
    func webViewWebContentProcessDidTerminate(_ webView:WKWebView) {
        if visible {failure="S’ha tancat el lector. Torna a obrir el calendari."}
        dispose()
    }
    private func js(_ source:String){web?.evaluateJavaScript(source,completionHandler:nil)}
    private func reply(_ id:Int,_ value:Any,error:String=""){
        let packet:[String:Any]=["id":id,"value":value,"error":error]
        guard let bytes=try? JSONSerialization.data(withJSONObject:packet) else {return}
        js("micaCalendarResult('\(bytes.base64EncodedString())')")
    }
    func showStatus(_ text:String){
        guard ready,visible else {return}
        js("micaCalendarStatus('\(Data(text.utf8).base64EncodedString())',false)")
    }
    func answer(_ yes:Bool){
        if let pending {reply(pending,yes)}
        pending=nil;prompt=nil
    }
    private func finish(_ value:[String:Any]?){
        let response=waiter;waiter=nil;timeout?.cancel();timeout=nil
        if let value {response?.resume(returning:value)}
        else {response?.resume(throwing:PocketError("No s’ha pogut llegir el calendari."))}
    }
    func snapshot(locations:Bool) async throws->DayAgenda {
        let invalid=PocketError("No s’ha pogut llegir una subscripció. Es conserva l’agenda anterior.")
        if web==nil {_=browser(present:false)}
        guard !failed else {throw invalid}
        finish(nil)
        ticket+=1
        let current=ticket
        let data=try await withCheckedThrowingContinuation { (reply:CheckedContinuation<[String:Any],Error>) in
            waiter=reply
            if ready {js("micaCalendarSnapshot(\(current))")}
            timeout=Task { [weak self] in
                try? await Task.sleep(for:.seconds(100))
                if !Task.isCancelled,self?.ticket==current {self?.finish(nil)}
            }
        }
        guard data["unavailable"] as? Bool != true,let rows=data["rows"] as? [[String:Any]],rows.count<=96 else {throw invalid}
        let now=Date()
        let visits=try rows.map { row->Appointment in
            guard let start=row["from"] as? Int64,let end=row["to"] as? Int64,let title=row["title"] as? String,
                  let item=Appointment(Date(timeIntervalSince1970:Double(start)),Date(timeIntervalSince1970:Double(end)),
                    row["allDay"] as? Bool ?? false,title,locations ? row["place"] as? String ?? "":"",
                    now:now,expanded:true,color:row["color"] as? Int ?? 0) else {throw invalid}
            return item
        }
        return DayAgenda(visits,at:now,incomplete:data["partial"] as? Bool ?? false,stale:data["stale"] as? Bool ?? false)
    }
    private func local(_ id:Int) async {
        guard let sync else {return}
        let day=try? await sync.preview()
        let rows:[[String:Any]]=day?.preview.map { e in
            ["from":e.begin,"to":e.end,"title":e.title,"place":e.place,"allDay":e.allDay,"color":e.color,"name":e.source]
        } ?? []
        let n=sync.chosen.count
        let note=n==0 ? "Tria els calendaris locals a Pocket." : day==nil ? "Revisa l’accés als calendaris." :
            "\(n) "+(n==1 ? "seleccionat":"seleccionats")+" · \(rows.count) "+(rows.count==1 ? "cita":"cites")
        let data:[String:Any]=["rows":rows,"partial":day?.previewPartial ?? true,"note":note,"name":"Calendaris locals",
            "connected":sync.peer != nil,"locations":sync.locations,"lead":sync.lead,"automatic":sync.active,
            "status":sync.status,"error":day==nil]
        reply(id,data)
    }
    fileprivate func receive(_ message:WKScriptMessage){
        guard message.webView===web,message.frameInfo.isMainFrame,message.name=="calendar",
              let raw=message.body as? String,raw.utf8.count<=240000,
              let packet=try? JSONSerialization.jsonObject(with:Data(raw.utf8)) as? [String:Any],
              let method=packet["method"] as? String,let sync else {return}
        let id=packet["id"] as? Int ?? 0,data=packet["data"] as? [String:Any] ?? [:]
        do {
            switch method {
            case "ready":
                ready=true
                if visible {js("micaCalendarPreview()")}
                if waiter != nil {js("micaCalendarSnapshot(\(ticket))")}
            case "failed":
                failed=true;finish(nil)
            case "load":reply(id,try vault.load())
            case "modified":sync.modified(withdraw:data["withdraw"] as? Bool ?? false)
            case "snapshot":
                if id==ticket {finish(data)}
            case "request":
                let request=try CalendarTransport.request(data)
                Task { [weak self,weak view=web,transport] in
                    do {
                        let value=try await transport(request)
                        if let view,view===self?.web {self?.reply(id,value)}
                    }catch {
                        if let view,view===self?.web {
                            self?.reply(id,false,error:"No s’ha pogut llegir el calendari per HTTPS. Revisa l’adreça, el certificat i el límit de 2 MiB.")
                        }
                    }
                }
            case "local":
                guard visible else {return}
                Task { [weak self] in await self?.local(id) }
            case "save":
                guard visible,ready,let list=data["list"] as? [[String:Any]] else {throw PocketError("Revisa la selecció.")}
                try vault.save(list);reply(id,true)
            case "confirm":
                guard visible,ready else {return}
                pending=id;prompt=data["name"] as? String ?? "Calendari"
            case "sync","clear":
                guard visible,ready,let presentedPeer,presentedPeer==sync.peer else {
                    reply(id,false,error:"Connecta la Mica i torna a obrir el calendari per confirmar la connexió.")
                    return
                }
                if method=="clear" {
                    sync.retire();reply(id,sync.status);return
                }
                guard sync.subscribed || !sync.chosen.isEmpty else {
                    reply(id,false,error:"Tria un calendari o activa una subscripció.");return
                }
                let automatic=data["automatic"] as? Bool ?? false
                reply(id,"Llegint el calendari…")
                sync.configure(sync.chosen,place:data["locations"] as? Bool ?? false,
                               automatic:automatic,minutes:data["lead"] as? Int ?? 0)
                if !automatic {sync.refresh(manual:true)}
            default:break
            }
        }catch {reply(id,false,error:"No s’ha pogut completar l’operació. Revisa la subscripció i el clauer.")}
    }
}
#if os(iOS)
private struct CalendarWeb:UIViewRepresentable {
    let page:CalendarPage
    func makeUIView(context:Context)->WKWebView {page.browser()}
    func updateUIView(_ uiView:WKWebView,context:Context){}
}
#else
private struct CalendarWeb:NSViewRepresentable {
    let page:CalendarPage
    func makeNSView(context:Context)->WKWebView {page.browser()}
    func updateNSView(_ nsView:WKWebView,context:Context){}
}
#endif
struct CalendarSheet:View {
    @ObservedObject var page:CalendarPage
    @Environment(\.dismiss) private var dismiss
    var body:some View {
        VStack(spacing:0){
            HStack{
                Text("Calendari").font(.title2.bold())
                Spacer()
                Button("Fet"){dismiss()}.keyboardShortcut(.defaultAction)
            }.padding()
            if !page.failure.isEmpty {Text(page.failure).padding()}
            CalendarWeb(page:page)
        }
        .background(Color(red:0.055,green:0.082,blue:0.086))
        .preferredColorScheme(.dark)
        #if os(macOS)
        .frame(minWidth:440,idealWidth:520,minHeight:550,idealHeight:760)
        #endif
        .onDisappear{page.close()}
        .alert("Elimina la subscripció?",isPresented:Binding(get:{page.prompt != nil},set:{_ in})){
            Button("Cancel·la",role:.cancel){page.answer(false)}
            Button("Elimina",role:.destructive){page.answer(true)}
        } message:{Text(page.prompt ?? "")}
    }
}
