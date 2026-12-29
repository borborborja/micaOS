import AppKit
import WebKit

// Silent, disposable WKWebView with the same packaged workshop as Mica Pocket.
// Model one acknowledged write at a time, before or after a notification.
@MainActor private final class Peer:StudioChannel {
    var peer:UUID?
    weak var studio:(any StudioEndpoint)?
    var payload=Data(),token="",digest="",size=0,kind="",waiting=false
    var pet="",hidden=0,changed=false,fault=false
    var chunks=0,accepted=0,appData=Data()
    var home=false,profile="",legacy=true,arranged=false,wireless=false
    var tasks=false,list=Data(),copies=false
    func tasksReply(_ line:(String)->Void){
        let rows=String(decoding:list,as:UTF8.self).split(separator:"\n")
        var crc=CRC32();crc.update(list)
        let source=rows.first.map{String($0.dropFirst(4))} ?? String(repeating:"0",count:16)
        line("J|\(crc.hex)|\(source)|\(max(0,rows.count-1))")
        for task in rows.dropFirst(){line("T|"+task)}
        line("=")
    }
    func studioWrite(_ bytes:Data,completion:@escaping (Bool)->Void) {
        precondition(bytes.count<=172 && bytes.count>=10 && bytes.first==64 && !waiting && peer != nil)
        waiting=true
        let id=String(decoding:bytes[2..<10],as:UTF8.self)
        func line(_ value:String){studio?.receive("@"+id+value)}
        let header=String(decoding:bytes,as:UTF8.self)
        switch bytes[1] {
        case 63:
            studio?.receive("@00000000!stale")
            line("H|\(hidden)|12453123|81522|62482|5623123|\((home ? 1:0)+(tasks ? 1:0))|\(pet.isEmpty ? 0:1)|0|1|0")
            if home {line("A|0|casa|1|\(profile.isEmpty ? 113:151)|20cd0498|Casa|2")}
            if tasks {line("A|1|tasques|1|\(list.isEmpty ? 98:list.count)|6939b3e0|Tasques|2")}
            if !pet.isEmpty {line("P|51326|\(pet)|73|NiuTest")}
            line("=")
        case 73:
            line("I|1|0.9.0-rc"+(legacy ? "7":"13")+"|0|0|1|74|"+String(repeating:"d",count:64));line("=")
        case 74:precondition(tasks);line("?");tasksReply(line)
        case 81:
            precondition(!legacy && bytes.count==10)
            line(copies ? "Q|1|00000001|2|5|0|0|0|0|0|0|0|1":"Q|1|00000000|0|0|0|0|0|0|0|0|0|1")
            line("=")
        case 78:
            precondition(!legacy && bytes.count==10)
            line("?")
            line(wireless ? "N|1|00000008|1|0|0|2":"N|1|00000007|1|0|0|1")
            line("W|1|4c6162")
            if wireless {line("W|1|4d6f62696c65")}
            line("=")
        case 75:
            if legacy {
                precondition(bytes.count==10)
                line("K|1|0||11||4||0")
            } else if header.hasSuffix("4") {
                let snapshot=arranged ? "K|4|8|80123D|0|-,-,-,-":"K|4|0||0|-,-,-,-"
                var crc=CRC32()
                crc.update(Data(snapshot.utf8))
                line(snapshot+"|"+crc.hex)
            } else {
                precondition(header.hasSuffix("2"))
                line("K|2|0||11||4||"+(arranged ? "8":"0")+"|0")
            }
            line("=")
        case 68:
            precondition(home)
            if profile.isEmpty {line("D|00000000|0|1|0|0|0|0|")}
            else {
                line("D|\(profile)|151|1|1|3|0|8123|ha.example.test")
                line("E|light.menjador|Menjador|1")
                line("E|sensor.cuina|Cuina|0")
                line("E|camera.entrada|Entrada|2")
            }
            line("=")
        case 43:
            precondition(header.utf8.count==23)
            token=id
            kind=String(decoding:bytes[10...10],as:UTF8.self)
            size=Int(String(decoding:bytes[11..<15],as:UTF8.self),radix:16)!
            digest=String(header.suffix(8))
            payload=Data()
        case 58:
            precondition(id==token && Int(String(decoding:bytes[10..<14],as:UTF8.self),radix:16)==payload.count)
            precondition(bytes.count==min(158,size-payload.count)+14)
            payload.append(bytes.dropFirst(14));chunks+=1
        case 61:
            var checksum=CRC32()
            checksum.update(payload)
            precondition(id==token && size==payload.count && digest==checksum.hex)
            line("?")
            if kind=="P" {precondition(size==51326);pet=digest;accepted+=1;line("+")}
            else if kind=="Y" {
                precondition(!legacy && !copies)
                precondition(String(decoding:payload,as:UTF8.self)=="MAB10000000025\n\nhttps://dav.example.org/Notes/\nlab\nonly-for-test")
                copies=true;line("+")
            }
            else if kind=="W" {
                var expected=Data([87,1,0,1,2,7,0,0,0,3,255])
                expected.append(Data("Lab".utf8))
                expected.append(contentsOf:[6,8])
                expected.append(Data("Mobilefixture!".utf8))
                precondition(payload==expected)
                wireless=true
                line("N|1|00000008|1|0|0|2")
                line("W|1|4c6162")
                line("W|1|4d6f62696c65")
                line("=")
            }
            else if kind=="L" {
                precondition(!legacy && !arranged && digest=="67fb688b")
                precondition(String(decoding:payload,as:UTF8.self)=="L1|d1e3b8eb|8|80123D")
                arranged=true;line("+")
            }
            else if kind=="A" && digest=="6939b3e0" {tasks=true;line("+")}
            else if kind=="T" {
                var old=CRC32();old.update(list)
                precondition(tasks && String(decoding:payload.prefix(8),as:UTF8.self)==old.hex)
                list=Data(payload.dropFirst(8));tasksReply(line)
            }
            else if kind=="A" && digest=="20cd0498" {home=true;line("+")}
            else if kind=="H" {precondition(home && digest=="f3a95aea");profile=digest;line("+")}
            else {precondition(kind=="A");appData=payload;line("!declined")}
        case 77:hidden=Int(header.suffix(3),radix:16)!;line("+")
        case 45:
            if home && header.hasSuffix("020cd0498") {line("?");home=false;profile="";line("+")}
            else {precondition(header.hasSuffix("8"+pet));line("?");pet="";line("+")}
        case 88:break
        default:preconditionFailure("Unexpected workshop operation")
        }
        let ok = !fault
        Task {@MainActor in
            await Task.yield()
            self.waiting=false
            completion(ok)
        }
    }
    func studioCancel(_ transaction:String){token=""}
    func studioUpdated(){changed=true}
}
@main @MainActor private struct StudioCheck {
    static func main()async {
        do {try await check()}
        catch {print("Workshop failed ·",error);exit(1)}
    }
    static func check()async throws {
        let smooth=try Data(contentsOf:URL(fileURLWithPath:"build/apple/Sol.micapet"))
        var checksum=CRC32()
        checksum.update(smooth)
        let verified=try PetFile.validate(smooth.base64EncodedString(),id:checksum.hex)
        let high=PetFile(name:"Sol",bytes:verified)
        precondition(high.image(0)?.width==144 && high.image(72)?.height==156 && high.image(73)==nil)
        var bad=smooth
        bad[376]=0
        var changed=CRC32()
        changed.update(bad)
        precondition((try? PetFile.validate(bad.base64EncodedString(),id:changed.hex))==nil)
        NSApplication.shared.setActivationPolicy(.prohibited)
        NSApplication.shared.appearance=NSAppearance(named:.darkAqua)
        let path=FileManager.default.currentDirectoryPath
        let html=try String(contentsOfFile:path+"/build/apple/Taller.html",encoding:.utf8)
        let temporary=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString,isDirectory:true)
        defer {try? FileManager.default.removeItem(at:temporary)}
        let peer=Peer()
        var profile=Profile();profile.provider = .custom
        let engine=StudioController(channel:peer,directory:temporary,profile:profile)
        var web=engine.attach(html:html)
        let rect=NSRect(x:0,y:0,width:440,height:845)
        let window=NSWindow(contentRect:rect,styleMask:[.borderless],backing:.buffered,defer:false)
        window.isReleasedWhenClosed=false
        window.contentView=web
        web.frame=rect
        defer {engine.detach();window.close()}
        func js(_ expr:String)async throws->Bool {
            let code="""
              (()=>{const root=document.querySelector('main')?.shadowRoot;
                if(!root)return false;const $=id=>root.getElementById(id);
                return Boolean(\(expr));})()
              """
            return try await web.evaluateJavaScript(code) as? Bool ?? false
        }
        func until(_ expr:String, progress:(() -> Int)?=nil)async throws{
            // The off-screen WebView can throttle acknowledged transfers on
            // hosted Macs. Keep the same stall deadline while data advances.
            var last=progress?() ?? 0, idle=0
            for _ in 0..<1200 {
                if try await js(expr) {return}
                let current=progress?() ?? 0
                idle = current>last ? 0 : idle+1
                if idle>=260 {break}
                last=current
                try await Task.sleep(nanoseconds:40_000_000)
            }
            let status=try? await web.evaluateJavaScript("document.querySelector('main')?.shadowRoot?.getElementById('status')?.textContent")
            throw PocketError("WKWebView \(expr) \(status ?? "no document") \(engine.failure)")
        }
        func click(_ id:String)async throws{_=try await js("$('\(id)').click()")}
        try await until("$('adopt').disabled && $('catalog').children.length===11 && !$('imagine').hidden")
        let scripted=try await js("($('prompt').value='Un mussol blau amb ulleres i un mocador groc que es digui NiuTest',$('create').click(),true)")
        precondition(scripted)
        try await until("$('petName').value==='NiuTest' && $('eyes').value==='ulleres' && $('species').value==='mussol'")
        if CommandLine.arguments.contains("--render") {
            try await Task.sleep(nanoseconds:260_000_000)
            let image=try await web.takeSnapshot(configuration:nil)
            guard let tiff=image.tiffRepresentation,let bitmap=NSBitmapImageRep(data:tiff),
                  let data=bitmap.representation(using:.png,properties:[:]) else {throw PocketError("Missing Mac workshop preview")}
            try data.write(to:URL(fileURLWithPath:path+"/build/previews/apple-taller.png"))
        }
        try await click("imagine")
        try await until("$('status').textContent.includes('Dibuixant')")
        for _ in 0..<80 where !engine.promptVisible {try await Task.sleep(nanoseconds:10_000_000)}
        precondition(engine.promptVisible)
        engine.promptVisible=false;engine.confirmDesign(false)
        try await until("$('status').textContent.includes('cancel·lada') && !$('pets').inert")
        try await click("keep")
        try await until("$('shelf').textContent.includes('NiuTest') && !$('pets').inert")
        try await click("quickPin")
        try await until("$('pinHere').getAttribute('aria-pressed')==='true' && !$('pets').inert")
        guard let portrait=await engine.shelf.selected() else {throw PocketError("Missing selected portrait")}
        precondition(portrait.name=="NiuTest" && portrait.image(0)?.width==36 && portrait.image(72)?.height==39)
        precondition(portrait.image(73)==nil && portrait.image(-1)==nil)
        let now=Date.now
        precondition(portrait.frame(now,jump:now,look:nil,mode:0,reduced:false)==26)
        precondition(portrait.frame(now,jump:now,look:nil,mode:1,reduced:true)==39)
        for i in 0..<16 {
            let a=CGFloat(i)*CGFloat.pi/8
            let point=CGPoint(x:50+30*sin(a),y:50-30*cos(a))
            let look=PetFile.sector(point,CGSize(width:100,height:100))
            precondition(look==i && portrait.frame(now,jump:nil,look:look,mode:2,reduced:false)==57+i)
        }
        try await click("exportPet")
        for _ in 0..<60 where !engine.exporting {try await Task.sleep(nanoseconds:50_000_000)}
        guard let file=engine.file else {throw PocketError("Missing export")}
        let bytes=file.bytes
        precondition(bytes.count==51326 && bytes==portrait.bytes && file.name.hasSuffix(".micapet"))
        let digest=String(file.name.dropFirst(5).prefix(8))
        let storage=temporary.appendingPathComponent("mascotes/"+digest)
        precondition(FileManager.default.fileExists(atPath:storage.path))
        var damaged=bytes;damaged[2011]^=1
        precondition((try? PetFile.validate(damaged.base64EncodedString(),id:digest))==nil)
        engine.exporting=false;engine.finishExport(true)
        try await until("!$('pets').inert")
        engine.detach()
        precondition(peer.studio==nil)
        web=engine.attach(html:html)
        window.contentView=web;web.frame=rect
        try await until("$('shelf').textContent.includes('NiuTest') && $('quickPin').getAttribute('aria-pressed')==='true'")
        try await click("quickPin")
        try await until("$('pinHere').getAttribute('aria-pressed')==='false' && !$('pets').inert")
        let released=await engine.shelf.selected()
        precondition(released==nil)
        try await click("pinHere")
        try await until("$('pinHere').getAttribute('aria-pressed')==='true' && !$('pets').inert")
        _=try await js("$('shelf').querySelector('button').click()")
        try await until("$('petName').value==='NiuTest' && $('species').value==='mussol'")
        peer.peer=UUID();engine.connection(peer.peer)
        try await until("!$('adopt').disabled && !$('pets').inert")
        try await click("menuTab")
        try await until("!$('physicalKeys').hidden && $('key-hold').value==='4' && $('key-triple').value==='11' && $('keyLayout').hidden && !$('key-shortcut').querySelector('[value=\"app.llanterna\"]')")
        try await click("arrangeTab")
        try await until("!$('arrange').inert && $('arrangeEmpty').textContent.includes('RC10') && $('arrangeEditor').hidden")
        try await click("designsTab")
        try await until("$('designSamples').children.length>=7 && !$('designSave').disabled")
        try await click("designSave")
        for _ in 0..<60 where !engine.exporting {try await Task.sleep(nanoseconds:50_000_000)}
        guard let source=engine.file else {throw PocketError("Missing .micaface export")}
        precondition(source.name=="marea.micaface" && String(decoding:source.bytes,as:UTF8.self).contains("MICA2"))
        engine.exporting=false;engine.finishExport(true)
        try await click("petsTab")
        try await click("adopt")
        try await until("$('status').textContent.includes('viu al rellotge') && $('petOnWatch').textContent.includes('NiuTest')",
                        progress:{peer.chunks})
        precondition(peer.payload==bytes && peer.pet==digest && peer.changed && peer.accepted==1 && peer.chunks==325)
        try await click("appsTab")
        _=try await js("$('catalog').querySelector('button').click()")
        try await until("$('status').textContent.includes('cancel·lat') && !$('apps').inert")
        precondition(String(decoding:peer.appData,as:UTF8.self).hasPrefix("MICA1|aigua|"))
        _=try await js("[...$('catalog').children].find(x=>x.textContent.includes('Home Assistant')).querySelector('button').click()")
        try await until("$('capacity').textContent==='1 / 8' && !$('apps').inert")
        let config="[...$('installed').querySelectorAll('button')].find(x=>x.textContent==='Configura').click()"
        _=try await js(config)
        try await until("!$('homeEditor').hidden && !$('apps').inert && !$('homeServer').hidden")
        _=try await js("($('homeURL').value='http://example.test:8123',$('homeURL').dispatchEvent(new Event('input')),$('homeSave').click())")
        try await until("!$('homeCleartext').hidden && !$('homeError').hidden && $('homeError').textContent.includes('IP privada')")
        _=try await js("($('homeURL').value='http://192.168.0.40:8123',$('homeURL').dispatchEvent(new Event('input')),$('homeSave').click())")
        try await until("$('homeError').textContent.includes('risc')")
        _=try await js("""
          ($('homeURL').value='https://ha.example.test:8123',$('homeURL').dispatchEvent(new Event('input')),
           $('homePin').click(),$('homeToken').value='eyJhbGciOi.IsolatedTestOnly.abcdefgh1234567890',
           $('homeTiles').querySelector('.homeID').value='light.menjador',
           $('homeTiles').querySelector('.homeID').dispatchEvent(new Event('input')),
           $('homeTiles').querySelector('.homeName').value='Menjador',$('homeTiles').querySelector('.homeControl').click(),
           $('homeAdd').click(),$('homeTiles').lastChild.querySelector('.homeID').value='sensor.cuina',
           $('homeTiles').lastChild.querySelector('.homeName').value='Cuina',
           $('homeAdd').click(),$('homeTiles').lastChild.querySelector('.homeID').value='camera.entrada',
           $('homeTiles').lastChild.querySelector('.homeID').dispatchEvent(new Event('input')),
           $('homeTiles').lastChild.querySelector('.homeName').value='Entrada',
           $('homeTiles').lastChild.querySelector('.homeStill').click(),$('homeSave').click())
          """)
        try await until("$('status').textContent.includes('Casa desada') && $('homeToken').value==='' && !$('apps').inert")
        precondition(peer.profile=="f3a95aea")
        _=try await js(config)
        try await until("!$('homeEditor').hidden && !$('apps').inert && $('homeKeep').checked && $('homePin').checked && $('homeAuth').hidden")
        try await until("$('homeTiles').lastChild.querySelector('.homeStill').checked && $('homeTiles').lastChild.querySelector('.homeControl').parentElement.hidden")
        if CommandLine.arguments.contains("--render") {
            _=try await js("window.scrollTo(0,0)")
            try await Task.sleep(nanoseconds:220_000_000)
            let image=try await web.takeSnapshot(configuration:nil)
            guard let tiff=image.tiffRepresentation,let bitmap=NSBitmapImageRep(data:tiff),
                  let data=bitmap.representation(using:.png,properties:[:]) else {throw PocketError("Missing Mac Casa preview")}
            try data.write(to:URL(fileURLWithPath:path+"/build/previews/apple-casa.png"))
        }
        _=try await js("($('homeURL').value='https://example.test',$('homeURL').dispatchEvent(new Event('input')))")
        try await until("!$('homeAuth').hidden && !$('homeKeep').checked && $('homeToken').value===''")
        try await click("homeExit")
        _=try await js("$('installed').querySelector('.danger').click()")
        try await until("$('capacity').textContent==='0 / 8' && !$('apps').inert")
        precondition(!peer.home && peer.profile.isEmpty)
        try await click("menuTab")
        _=try await js("($('switches').querySelector('input').click(),$('applyMenu').click())")
        try await until("$('status').textContent.includes('Menú desat') && !$('menu').inert")
        precondition(peer.hidden==1)
        try await click("petsTab")
        _=try await js("$('petOnWatch').querySelector('button').click()")
        try await until("$('status').textContent.includes('recuperat') && !$('pets').inert")
        precondition(peer.pet.isEmpty)
        _=try await js("($('shelf').querySelector('.danger').click(),$('shelf').querySelector('.danger').click())")
        try await until("!$('shelf').textContent.includes('NiuTest')")
        let deleted=await engine.shelf.selected()
        precondition(deleted==nil && !FileManager.default.fileExists(atPath:storage.path))
        peer.peer=nil;engine.connection(nil)
        try await until("$('adopt').disabled && $('applyMenu').disabled && $('status').textContent.includes('sense connexió')")
        let photo=try String(contentsOfFile:path+"/tests/coat.js",encoding:.utf8)
        let opened=try await js(photo)
        precondition(opened)
        try await until("!$('coatLab').hidden && !$('coatApply').disabled && !$('pets').inert")
        _=try await js("($('coatShape').value='gos',$('coatShape').dispatchEvent(new Event('change')),$('coatApply').click())")
        try await until("!$('coatBadge').hidden && $('species').value==='gos' && $('coatLab').hidden")
        try await until("!$('coatPhoto').getContext('2d').getImageData(0,0,600,408).data.some(Boolean)")
        _=try await js("($('petName').value='BoscTest',$('keep').click())")
        try await until("$('shelf').textContent.includes('BoscTest') && !$('pets').inert")
        try await click("coatReset")
        try await until("$('coatBadge').hidden")
        engine.detach()
        web=engine.attach(html:html)
        window.contentView=web;web.frame=rect
        try await until("$('shelf').textContent.includes('BoscTest')")
        _=try await js("$('shelf').querySelector('button').click()")
        try await until("!$('coatBadge').hidden && $('species').value==='gos' && $('petName').value==='BoscTest'")
        peer.legacy=false;peer.peer=UUID();engine.connection(peer.peer)
        try await until("!$('pets').inert && !$('adopt').disabled")
        try await click("arrangeTab")
        try await until("!$('arrange').inert && $('arrangeList').children.length===4")
        _=try await js("""
          ($('arrangeAdd').click(),$('arrangeWidgets').click(),$('arrangeChoices').firstChild.click(),
           $('arrangeFaces').click(),$('arrangeChoices').firstChild.click(),$('arrangeAdd').click(),
           $('arrangeList').lastChild.querySelector('.deckGrip').click(),$('arrangeList').querySelector('.deckMove button').click(),
           $('arrangeList').firstChild.querySelector('.deckPage').click(),$('arrangeSync').click())
          """)
        try await until("$('status').textContent.includes('Inici sincronitzat') && !$('arrange').inert && $('arrangeSync').disabled")
        precondition(peer.arranged)
        try await click("wifiTab")
        try await until("!$('wifi').inert && !$('wifi').hidden")
        _=try await js("$('wifiRemote').querySelector('.wnAction').click()")
        try await until("$('wifiRemote').querySelector('.wnName b')?.textContent==='Lab' && !$('wifi').inert")
        _=try await js("""
          ($('wifiRemote').querySelector('.wnAdd').click(),
           $('wifiRemote').querySelector('[placeholder]').value='Mobile',
           $('wifiRemote').querySelector('[type=password]').value='fixture!',
           $('wifiRemote').querySelectorAll('.wnAction')[1].click())
          """)
        try await until("$('wifiRemote').textContent.includes('desats i verificats') && !$('wifi').inert")
        precondition(peer.wireless)
        try await until("$('wifiRemote').querySelectorAll('.wnName').length===2 && !$('wifiRemote').querySelector('[type=password]').value")
        try await click("backupTab")
        try await until("!$('wifiRemote').querySelector('.wnName')")
        let panel="$('backupRemote').shadowRoot"
        try await until("!\(panel).getElementById('editPanel').hidden && \(panel).getElementById('android').disabled && !$('backup').inert")
        _=try await js("""
          (()=>{const f=id=>\(panel).getElementById(id);
            f('dav').click();f('folder').value='https://dav.example.org/Notes';
            f('login').value='lab';f('password').value='only-for-test';
            f('power').click();f('erase').click();return true})()
          """)
        try await until("!\(panel).getElementById('save').disabled")
        try await Task.sleep(nanoseconds:140_000_000)
        precondition(engine.backupPending && engine.pendingEdits)
        _=try await js("\(panel).getElementById('save').click()")
        try await until("\(panel).getElementById('notice').textContent.includes('verificada') && !\(panel).getElementById('password').value")
        try await Task.sleep(nanoseconds:140_000_000)
        precondition(peer.copies && !engine.backupPending)
        try await click("arrangeTab")
        try await until("\(panel).getElementById('editPanel').hidden && !\(panel).getElementById('folder').value")
        print("WKWebView audio · DAV only, pending edits, approved write, verification, credentials cleared OK")
        print("WKWebView Wi-Fi · list consent, W1, retain existing password by reference, verified update and cleared editor OK")
        try await click("sync")
        try await until("!$('arrange').inert && [...$('arrangeList').children].map(r=>r.dataset.code).join('')==='80123D'")
        _=try await js("$('arrangeList').lastChild.querySelector('.deckHide').click()")
        try await until("$('arrangeList').children.length===5 && !$('arrangeSync').disabled")
        let samePeer=peer.peer
        try await Task.sleep(nanoseconds:140_000_000)
        precondition(engine.homePending)
        peer.peer=nil;engine.connection(nil)
        try await until("$('arrangeEmpty').textContent.includes('Esborrany pendent')")
        peer.peer=samePeer;engine.connection(samePeer)
        try await until("!$('arrange').inert && !$('arrangeEditor').hidden && !$('arrangeSync').disabled && $('arrangeList').children.length===5")
        try await click("arrangeUndo")
        try await until("$('arrangeList').children.length===6 && $('arrangeSync').disabled")
        try await Task.sleep(nanoseconds:140_000_000)
        precondition(!engine.homePending)
        _=try await js("$('arrangeList').lastChild.querySelector('.deckHide').click()")
        peer.peer=UUID();engine.connection(peer.peer)
        try await until("!$('arrange').inert && !$('arrangeEditor').hidden && $('arrangeSync').disabled && $('arrangeList').children.length===6")
        let suite="cat.micaos.tasks.check."+UUID().uuidString
        let prefs=UserDefaults(suiteName:suite)!
        defer{prefs.removePersistentDomain(forName:suite)}
        engine.taskVault=CalendarVault(prefs:prefs)
        var secret="",writes=0,stored=""
        engine.taskVault.readKey={_ in secret};engine.taskVault.storeKey={value,_ in secret=value}
        try engine.taskVault.save([["id":"ffeeddccbbaa9900","url":"https://dav.example.test/tasks/",
            "kind":"dav","login":"lab","password":"ephemeral","name":"Llista de prova"]])
        engine.taskTransport={request in
            precondition(request.value(forHTTPHeaderField:"Authorization")=="Basic "+Data("lab:ephemeral".utf8).base64EncodedString())
            if request.httpMethod=="PUT" {
                writes+=1
                precondition(request.value(forHTTPHeaderField:"If-None-Match")=="*")
                stored=String(decoding:request.httpBody!,as:UTF8.self)
                precondition(stored.contains("BEGIN:VTODO") && stored.contains("SUMMARY:Cafè"))
                return ["status":201]
            }
            precondition(request.httpMethod=="REPORT" && String(decoding:request.httpBody!,as:UTF8.self).contains("VTODO"))
            let resource=stored.isEmpty ? "":"<d:response><d:href>/tasks/a.ics</d:href><d:propstat><d:prop><d:getetag>\"tag\"</d:getetag><c:calendar-data>\(stored)</c:calendar-data></d:prop><d:status>HTTP/1.1 200 OK</d:status></d:propstat></d:response>"
            return ["status":207,"body":"<d:multistatus xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\">\(resource)</d:multistatus>"]
        }
        try await click("appsTab")
        _=try await js("[...$('catalog').children].find(x=>x.textContent.includes('Tasques')).querySelector('button').click()")
        try await until("$('installed').textContent.includes('Gestiona') && !$('apps').inert")
        _=try await js("$('installed').querySelector('button').click()")
        try await until("!$('taskEditor').hidden && !$('apps').inert")
        _=try await js("($('taskTitle').value='Cafè',$('taskAdd').click(),$('taskSave').click())")
        try await until("$('taskMessage').textContent.includes('desada') && !$('apps').inert")
        _=try await js("$('taskDav').open=true")
        try await until("!$('taskSourceBox').hidden")
        _=try await js("($('taskSource').selectedIndex=1,$('taskSource').dispatchEvent(new Event('change')),$('taskCompare').click())")
        try await until("!$('taskReview').hidden && !$('apps').inert")
        _=try await js("(()=>{const s=$('taskChanges').querySelector('select');s.value='create';s.dispatchEvent(new Event('change'));$('taskApply').click()})()")
        try await until("$('taskMessage').textContent.includes('verificada') && !$('apps').inert")
        precondition(writes==1 && !String(decoding:peer.list,as:UTF8.self).contains("ephemeral"))
        print("WKWebView · Tasques catalogue, read, edit, encrypted CalDAV source, REPORT and conditional creation through test transport OK")
        print("WKWebView OK · same and different peers, home read, add, move, active clock, save, reload, remove and undo · Casa cameras, setup, HTTP risk, token isolation, local JPEG coat and reload, opt-in model, local creation, portrait and 16 directions, export, storage, reopen, 325 chunks, refusal, menu, restore, disconnect · CRC \(digest)")
    }
}
