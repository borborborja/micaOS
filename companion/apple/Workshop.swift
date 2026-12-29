import CryptoKit
import SwiftUI
import UniformTypeIdentifiers
import WebKit

extension UTType {
    static let micaFace=UTType(exportedAs:"cat.micaos.micaface",conformingTo:.json)
    static let micaApp=UTType(exportedAs:"cat.micaos.micaapp",conformingTo:.data)
    static let micaPet=UTType(exportedAs:"cat.micaos.micapet",conformingTo:.data)
}

struct PetFile:Transferable {
    let name:String,bytes:Data
    static var transferRepresentation:some TransferRepresentation {
        DataRepresentation(exportedContentType:.micaPet){item in item.bytes}
        DataRepresentation(exportedContentType:.micaFace){item in item.bytes}
        DataRepresentation(exportedContentType:.micaApp){item in item.bytes}
    }
    var type:UTType {
        if name.hasSuffix(".micaface") {return .micaFace}
        if name.hasSuffix(".micaapp") {return .micaApp}
        return .micaPet
    }
    static let jsonLimit=1_048_576+8192
    // A packet has an independent dictionary for each pose. Validate the
    // source ranges before expanding anything into the current frame.
    private static func detail(_ data:Data,_ frame:Int)->[UInt8]? {
        guard data.count>=224,frame>=0,frame<Int(data[4]),data[4]==57 || data[4]==73,
              data[7]==8 || data[7]==12 else {return nil}
        var at=224+2*Int(data[4])
        guard at<=data.count else {return nil}
        func length(_ f:Int)->Int {Int(data[224+2*f])+256*Int(data[225+2*f])}
        for i in 0..<frame {at+=length(i)}
        let end=at+length(frame),unit=Int(data[7])
        guard end<=data.count,frame+1<Int(data[4]) || end==data.count else {return nil}
        var out=[UInt8](repeating:0,count:156*unit*unit)
        var n=0
        while at<end {
            let tag=Int(data[at]);at+=1
            let len=tag<128 ? tag+1 : (tag&63)+3
            guard len<=out.count-n else {return nil}
            if tag<128 {
                guard len<=end-at else {return nil}
                for j in 0..<len {out[n+j]=data[at+j]}
                at+=len
            }else if tag<192 {
                guard at<end else {return nil}
                let value=data[at];at+=1
                for j in 0..<len {out[n+j]=value}
            }else{
                guard end-at>=2 else {return nil}
                let distance=Int(data[at])+256*Int(data[at+1]);at+=2
                guard distance>0,distance<=n else {return nil}
                for j in 0..<len {out[n+j]=out[n+j-distance]}
            }
            n+=len
        }
        return n==out.count ? out:nil
    }
    static func validate(_ encoded:String,id:String)throws->Data {
        let invalid=PocketError("Aquesta mascota no és vàlida.")
        guard encoded.utf8.count<=1_048_576,let data=Data(base64Encoded:encoded),
              (17666...786432).contains(data.count),data.prefix(3)==Data("MPX".utf8),
              data[4]==57 || data[4]==73,data[5]<4,(1...24).contains(data[6]),
              data[(8+Int(data[6]))..<32].allSatisfy({$0==0}),
              let name=String(data:data[8..<(8+Int(data[6]))],encoding:.utf8),
              !name.contains("|"),name==name.trimmingCharacters(in:.whitespacesAndNewlines) else {throw invalid}
        var crc=CRC32()
        crc.update(data)
        guard crc.hex==id else {throw invalid}
        if data[3]==50 {
            for f in 0..<Int(data[4]) {
                guard let pixels=detail(data,f) else {throw invalid}
                var ink=0
                for p in pixels where p != 0 {
                    if (p&63)==0 {throw invalid}
                    ink+=1
                }
                guard ink>=8,ink<pixels.count else {throw invalid}
            }
        }else{
            guard data[3]==49,data[7]==0,Int(data[4])*702+80==data.count else {throw invalid}
        }
        return data
    }
}

// One file per design, stored separately from the chat and voice library.
actor PetShelf {
    let root:URL
    init(_ directory:URL){root=directory.appendingPathComponent("mascotes",isDirectory:true)}
    private func identifier(_ s:String)->Bool {s.utf8.count==8 && s.utf8.allSatisfy{(48...57).contains($0)||(97...102).contains($0)}}
    private var choice:URL {root.appendingPathComponent("active")}
    private var activeID:String {
        guard (try? choice.resourceValues(forKeys:[.fileSizeKey]).fileSize)==8,
              let id=try? String(contentsOf:choice,encoding:.utf8),identifier(id),
              FileManager.default.fileExists(atPath:root.appendingPathComponent(id).path) else {return ""}
        return id
    }
    private func read(_ id:String)throws->(raw:Data,bytes:Data) {
        let invalid=PocketError("Revisa la col·lecció de mascotes.")
        guard identifier(id) else {throw invalid}
        let url=root.appendingPathComponent(id)
        let info=try url.resourceValues(forKeys:[.fileSizeKey,.isRegularFileKey])
        guard info.isRegularFile==true,let count=info.fileSize,count<=PetFile.jsonLimit else {throw invalid}
        let raw=try Data(contentsOf:url)
        guard let value=try JSONSerialization.jsonObject(with:raw) as? [String:Any],
              let body=value["payload"] as? String else {throw invalid}
        return (raw,try PetFile.validate(body,id:id))
    }
    func selected()->PetFile? {
        let id=activeID
        guard !id.isEmpty,let bytes=try? read(id).bytes,
              let name=String(data:bytes[8..<8+Int(bytes[6])],encoding:.utf8) else {return nil}
        return PetFile(name:name,bytes:bytes)
    }
    private func store(_ raw:Data,at url:URL)throws {
        #if os(iOS)
        try raw.write(to:url,options:[.atomic,.completeFileProtection])
        #else
        try raw.write(to:url,options:.atomic)
        #endif
        guard try Data(contentsOf:url)==raw else {throw PocketError("No s’ha pogut desar la mascota.")}
    }
    func request(_ packet:Data)throws->Data {
        let invalid=PocketError("Revisa la col·lecció de mascotes.")
        guard let message=try JSONSerialization.jsonObject(with:packet) as? [String:Any],
              let op=message["op"] as? String else {throw invalid}
        let fm=FileManager.default
        try fm.createDirectory(at:root,withIntermediateDirectories:true,attributes:[.posixPermissions:0o700])
        let files=try fm.contentsOfDirectory(at:root,includingPropertiesForKeys:[.contentModificationDateKey,.isRegularFileKey])
            .filter{identifier($0.lastPathComponent) && (try? $0.resourceValues(forKeys:[.isRegularFileKey]))?.isRegularFile==true}
        if op=="list" {
            let dated=try files.map{($0.lastPathComponent,try $0.resourceValues(forKeys:[.contentModificationDateKey]).contentModificationDate ?? .distantPast)}
            return try JSONSerialization.data(withJSONObject:dated.sorted{$0.1>$1.1}.map{$0.0})
        }
        if op=="selected" {return try JSONSerialization.data(withJSONObject:activeID,options:.fragmentsAllowed)}
        guard let id=message["id"] as? String else {throw invalid}
        let ok=Data("true".utf8)
        if op=="select" {
            if id.isEmpty {
                if fm.fileExists(atPath:choice.path){try fm.removeItem(at:choice)}
            }else{
                _=try read(id)
                try store(Data(id.utf8),at:choice)
            }
            return ok
        }
        guard identifier(id) else {throw invalid}
        // FileManager may enumerate relative URLs on macOS. Match the validated basename.
        let match=files.first{$0.lastPathComponent==id}
        let url=root.appendingPathComponent(id)
        if op=="del" {
            if activeID==id {try fm.removeItem(at:choice)}
            if let match {try fm.removeItem(at:match)}
            return ok
        }
        if op=="read" {return try read(id).raw}
        guard op=="put",files.count<8 || match != nil,
              let value=message["value"] as? [String:Any],let body=value["payload"] as? String else {throw invalid}
        let bytes=try PetFile.validate(body,id:id)
        if match != nil,try read(id).bytes != bytes {throw invalid}
        let raw=try JSONSerialization.data(withJSONObject:value,options:.withoutEscapingSlashes)
        guard raw.count<=PetFile.jsonLimit else {throw invalid}
        try store(raw,at:url)
        return ok
    }
}

// Decode just the current pose. The same saved file drives both devices.
extension PetFile {
    func image(_ frame:Int)->CGImage? {
        guard bytes.count>=80,frame>=0,frame<Int(bytes[4]) else {return nil}
        let smooth=bytes[3]==50,unit=smooth ? Int(bytes[7]):3
        let width=12*unit,height=13*unit
        let pixels=smooth ? Self.detail(bytes,frame):nil
        guard smooth ? pixels != nil : 80+702*(frame+1)<=bytes.count else {return nil}
        var rgba=[UInt8](repeating:0,count:width*height*4)
        for i in 0..<(width*height) {
            let index:Int,alpha:Int
            if let pixels {
                index=Int(pixels[i]&63);alpha=(255*(Int(pixels[i]>>6)+1)+2)/4
            }else{
                let both=bytes[80+frame*702+i/2]
                index=Int(i%2==0 ? both>>4:both&15);alpha=255
            }
            if index==0 {continue}
            for k in 0..<3 {rgba[4*i+k]=UInt8((Int(bytes[32+index*3+k])*alpha+127)/255)}
            rgba[4*i+3]=UInt8(alpha)
        }
        guard let provider=CGDataProvider(data:Data(rgba) as CFData) else {return nil}
        return CGImage(width:width,height:height,bitsPerComponent:8,bitsPerPixel:32,bytesPerRow:width*4,
                       space:CGColorSpaceCreateDeviceRGB(),bitmapInfo:CGBitmapInfo(rawValue:CGImageAlphaInfo.premultipliedLast.rawValue),
                       provider:provider,decode:nil,shouldInterpolate:smooth,intent:.defaultIntent)
    }
    static func sector(_ p:CGPoint,_ size:CGSize)->Int? {
        let x=p.x-size.width/2,y=p.y-size.height/2
        if hypot(x,y)<size.width*0.07 {return nil}
        return (16+Int((atan2(x,-y)*8/CGFloat.pi).rounded()))%16
    }
    func frame(_ now:Date,jump:Date?,look:Int?,mode:Int,reduced:Bool)->Int {
        if let look,(0..<16).contains(look),bytes[4]==73 {return 57+look}
        let start=mode==1 ? 39:mode==2 ? 45:mode==3 ? 51:0
        if reduced {return start}
        let rate=[1.0,0.8,1.35,0.92][Int(bytes[5])]
        if let jump {
            let elapsed=now.timeIntervalSince(jump)/(0.115*rate)
            if elapsed>=0 && elapsed<10 {return 26+Int(elapsed)%5}
        }
        let step=(start==0 ? 0.245:0.145)*rate
        return start+Int(abs(now.timeIntervalSinceReferenceDate)/step)%6
    }
}

struct PocketPortrait:View {
    let pet:PetFile
    var mode:Int
    @Environment(\.accessibilityReduceMotion) private var reduced
    @Environment(\.scenePhase) private var phase
    @GestureState private var look:Int?
    @State private var hover:Int?
    @State private var jump:Date?
    @ViewBuilder private func image(_ now:Date)->some View {
        let f=pet.frame(now,jump:jump,look:look ?? hover,mode:mode,reduced:reduced)
        if let pose=pet.image(f) {
            Image(decorative:pose,scale:1).interpolation(pet.bytes[3]==50 ? .high:.none).resizable().scaledToFit()
        }
    }
    var body:some View {
        GeometryReader { area in
            Group {
                if reduced || phase == .background {image(.now)}
                else {
                    TimelineView(.periodic(from:.now,by:0.08)) { clock in image(clock.date) }
                }
            }.frame(maxWidth:.infinity,maxHeight:.infinity)
                .contentShape(Rectangle())
                .gesture(DragGesture(minimumDistance:0).updating($look){value,state,_ in
                    state=PetFile.sector(value.location,area.size)
                }.onEnded{ _ in hover=nil;jump = .now })
                .onContinuousHover { point in
                    if case .active(let p)=point {hover=PetFile.sector(p,area.size)}
                    else {hover=nil}
                }
        }
        .accessibilityElement(children:.ignore).accessibilityLabel(pet.name)
        .accessibilityAddTraits(.isButton).accessibilityHint("Toca per saltar")
        .accessibilityAction {jump = .now}
    }
}

@MainActor final class StudioController:NSObject,ObservableObject,WKScriptMessageHandler,WKNavigationDelegate,WKUIDelegate,StudioEndpoint {
    let channel:any StudioChannel
    let profile:Profile
    let shelf:PetShelf
    var taskVault=CalendarVault(prefs:.standard)
    var taskTransport:(URLRequest) async throws->[String:Any]=CalendarTransport.send
    @Published var file:PetFile?
    @Published var exporting=false
    @Published var promptVisible=false
    @Published var homePending=false
    @Published var tasksPending=false
    @Published var backupPending=false
    var pendingEdits:Bool {homePending || tasksPending || backupPending}
    @Published var failure=""
    private var exportKey:Int?
    private var idea:(Int,String)?
    private var generation:Task<Void,Never>?
    private weak var browser:WKWebView?
    private var transaction="",opened=false
    private var watch:UUID?,previousPeer:UUID?
    private let initialTab:String
    init(channel:any StudioChannel,directory:URL,profile:Profile,tab:String="pets"){
        initialTab=tab
        self.channel=channel;self.profile=profile;shelf=PetShelf(directory)
    }

    func attach(html:String?=nil)->WKWebView {
        let settings=WKWebViewConfiguration()
        settings.websiteDataStore=WKWebsiteDataStore.nonPersistent()
        settings.preferences.javaScriptCanOpenWindowsAutomatically=false
        settings.userContentController.add(self,name:"studio")
        let view=WKWebView(frame:.zero,configuration:settings)
        browser=view
        view.navigationDelegate=self
        view.uiDelegate=self
        view.underPageBackgroundColor = .init(red:16/255,green:22/255,blue:23/255,alpha:1)
        #if os(iOS)
        view.isOpaque=false
        view.scrollView.contentInsetAdjustmentBehavior = .never
        #endif
        guard let source=html ?? Bundle.main.url(forResource:"Taller",withExtension:"html")
            .flatMap({try? String(contentsOf:$0,encoding:.utf8)}) else {
            Task {@MainActor in self.failure="No s’ha trobat el taller al paquet de Mica Pocket."}
            return view
        }
        channel.studio=self;watch=channel.peer
        opened=false
        view.loadHTMLString(source,baseURL:nil)
        return view
    }
    func detach() {
        browser?.configuration.userContentController.removeScriptMessageHandler(forName:"studio")
        browser?.navigationDelegate=nil;browser?.uiDelegate=nil
        browser?.stopLoading();browser=nil
        generation?.cancel();generation=nil
        if channel.studio===self {
            channel.studio=nil
            if !transaction.isEmpty,let watch,channel.peer==watch {channel.studioCancel(transaction)}
        }
        transaction="";watch=nil;previousPeer=nil;homePending=false;tasksPending=false;backupPending=false
    }
    func webView(_ view:WKWebView,decidePolicyFor action:WKNavigationAction,
                 decisionHandler:@escaping @MainActor (WKNavigationActionPolicy)->Void) {
        let initial=view===browser && !opened && action.targetFrame?.isMainFrame==true &&
            action.navigationType == .other && action.request.url?.absoluteString=="about:blank"
        if initial {opened=true}
        decisionHandler(initial ? .allow:.cancel)
    }
    func webViewWebContentProcessDidTerminate(_ webView:WKWebView) {
        detach();failure="El taller s’ha interromput. Tanca’l i torna’l a obrir."
    }
    #if os(macOS)
    func webView(_ view:WKWebView,runOpenPanelWith parameters:WKOpenPanelParameters,initiatedByFrame frame:WKFrameInfo,
                 completionHandler:@escaping @MainActor ([URL]?)->Void) {
        guard view===browser,frame.isMainFrame,let window=view.window else {completionHandler(nil);return}
        let panel=NSOpenPanel()
        panel.canChooseFiles=true;panel.canChooseDirectories=false;panel.allowsMultipleSelection=false
        panel.beginSheetModal(for:window){answer in completionHandler(answer == .OK ? panel.urls:nil)}
    }
    #endif
    private func post(_ message:[String:Any]) {
        // Structured arguments keep filenames, titles and model text out of executable JavaScript.
        browser?.callAsyncJavaScript("window.micaNative(packet)",arguments:["packet":message],
                                     in:nil,in:.page,completionHandler:nil)
    }
    private func ok(_ key:Int,_ value:Any=true){post(["key":key,"value":value])}
    private func reject(_ key:Int,_ text:String){post(["key":key,"error":text])}
    func connection(_ peer:UUID?) {
        let same=peer == nil || peer == previousPeer
        if let peer {previousPeer=peer}
        watch=peer;transaction=""
        post(["type":"link","connected":peer != nil,"sameWatch":same])
    }
    func receive(_ line:String) {
        guard let watch,watch==channel.peer,!transaction.isEmpty,line.hasPrefix("@"+transaction),line.utf8.count<=143 else {return}
        if let code=line.dropFirst(9).first,"+=!".contains(code){transaction=""}
        post(["type":"line","line":line])
    }
    private func send(_ frame:String,key:Int)throws {
        let invalid=PocketError("Revisa l’enllaç amb la Mica.")
        guard channel.studio===self,let watch,watch==channel.peer,frame.utf8.count<=232,
              let data=Data(base64Encoded:frame),(10...172).contains(data.count),data[0]==64,
              "?DIKSNJQ+:=-MX".utf8.contains(data[1]) else {throw invalid}
        let id=String(decoding:data[2..<10],as:UTF8.self)
        guard id.utf8.count==8,let token=UInt32(id,radix:16),token != 0,
              id==String(format:"%08x",token) else {throw invalid}
        if ":=X".utf8.contains(data[1]) {
            guard id==transaction else {throw invalid}
        }else {transaction=id}
        if data[1]==88 {transaction=""}
        channel.studioWrite(data){[weak self] accepted in
            if accepted {self?.ok(key)}
            else {self?.reject(key,"La Mica no ha acceptat el paquet. Comprova l’enllaç i torna-hi.")}
        }
    }
    func finishExport(_ success:Bool) {
        guard let key=exportKey else {return}
        exportKey=nil;file=nil
        if success {ok(key)}
        else {reject(key,"El fitxer no s’ha exportat.")}
    }
    func confirmDesign(_ accepted:Bool) {
        guard let (key,prompt)=idea else {return}
        idea=nil
        guard accepted else {reject(key,"Creació cancel·lada.");return}
        generation=Task { [weak self,profile] in
            defer {self?.generation=nil}
            do {
                let lang=profile.provider == .apple ? "en":"ca"
                let answer=try await Assistant.ask(prompt,profile:profile,history:[],memory:"",language:lang)
                if !Task.isCancelled {self?.ok(key,answer)}
            }catch{if !Task.isCancelled {self?.reject(key,"La IA no ha respost. Pots continuar en local.")}}
        }
    }
    func userContentController(_ handler:WKUserContentController,didReceive message:WKScriptMessage) {
        guard message.name=="studio",message.frameInfo.isMainFrame,browser != nil,
              message.webView===browser,opened,let raw=message.body as? String,raw.utf8.count<=PetFile.jsonLimit+1024 else {return}
        let packet=Data(raw.utf8)
        guard let item=try? JSONSerialization.jsonObject(with:packet) as? [String:Any],
              let key=item["key"] as? Int,key>0,let action=item["action"] as? String,
              packet.count<=90000 || action=="library" || action=="export" else {return}
        do {
            switch action {
            case "ready":
                watch=channel.peer;previousPeer=watch
                ok(key,["connected":watch != nil,"tab":initialTab,"ai":profile.provider != .none,"provider":profile.provider.rawValue])
            case "pendingBackup":
                backupPending=item["value"] as? Bool == true
                ok(key)
            case "pendingTasks":
                tasksPending=item["value"] as? Bool == true
                ok(key)
            case "pendingHome":
                homePending=item["value"] as? Bool == true
                ok(key)
            case "send":try send(item["frame"] as? String ?? "",key:key)
            case "changed":
                if channel.studio===self,watch != nil,channel.peer==watch {channel.studioUpdated()}
                ok(key)
            case "taskDigest":
                guard let text=item["value"] as? String,text.utf8.count<=4096 else {throw PocketError("Valor massa llarg.")}
                ok(key,SHA256.hash(data:Data(text.utf8)).prefix(8).map{String(format:"%02x",$0)}.joined())
            case "taskSources","taskRequest":
                guard let owner=watch,owner==channel.peer else {throw PocketError("Connecta la Mica.")}
                let vault=taskVault
                if action=="taskSources" {
                    let sources=try vault.load().filter{($0["kind"] as? String)=="dav"}
                    ok(key,sources.map{source in source.filter{["name","url","id","login"].contains($0.key)}})
                    return
                }
                guard var data=item["request"] as? [String:Any] else {throw PocketError("Falta la petició.")}
                if let saved=data["saved"] as? String {
                    guard let account=try vault.load().first(where:{record in
                        (record["kind"] as? String)=="dav" && (record["id"] as? String)==saved &&
                        (record["url"] as? String)==(data["url"] as? String) &&
                        (record["login"] as? String)==(data["login"] as? String)
                    }) else {throw PocketError("Revisa la subscripció.")}
                    data["login"]=account["login"];data["password"]=account["password"]
                }
                let request=try CalendarTransport.request(data,tasks:true)
                Task { [weak self] in
                    guard let self,self.opened,self.channel.peer==owner else {return}
                    do {
                        let result=try await self.taskTransport(request)
                        if self.opened && self.channel.peer==owner {self.ok(key,result)}
                    }catch{self.reject(key,"No s’ha pogut accedir a les tasques. Revisa la connexió i els permisos de CalDAV.")}
                }
            case "library":
                Task { [weak self,shelf] in
                    do {
                        let data=try await shelf.request(packet)
                        let result=try JSONSerialization.jsonObject(with:data,options:.fragmentsAllowed)
                        self?.ok(key,result)
                    } catch { self?.reject(key,"No s’ha pogut accedir a la col·lecció. Comprova l’espai del dispositiu.") }
                }
            case "design":
                guard exportKey==nil,let name=item["name"] as? String,let content=item["content"] as? String,
                      name.range(of:"^[a-z][a-z0-9_]{0,11}\\.mica(face|app)$",options:.regularExpression) != nil,
                      let bytes=Data(base64Encoded:content),bytes.count<=65536,
                      let json=try JSONSerialization.jsonObject(with:bytes) as? [String:Any],
                      json["format"] as? String=="MICA2",let id=json["id"] as? String,let kind=json["kind"] as? String,
                      name==id+".mica"+kind else {throw PocketError("Revisa el fitxer MICA2.")}
                file=PetFile(name:name,bytes:bytes);exportKey=key
                exporting=true
            case "export":
                guard exportKey==nil,let name=item["name"] as? String,let content=item["content"] as? String,
                      name.range(of:"^mica-[0-9a-f]{8}\\.micapet$",options:.regularExpression) != nil
                else {throw PocketError("Revisa el nom del fitxer.")}
                let id=String(name.dropFirst(5).prefix(8))
                file=PetFile(name:name,bytes:try PetFile.validate(content,id:id));exportKey=key
                exporting=true
            case "imagine":
                guard idea==nil,generation==nil,profile.provider != .none,
                      let prompt=item["prompt"] as? String,!prompt.isEmpty,prompt.utf8.count<=5400
                else {throw PocketError("Tria un assistent a Ajustos i escriu una descripció.")}
                idea=(key,prompt);promptVisible=true
            default:throw PocketError("Operació desconeguda.")
            }
        }catch {reject(key,"Revisa el format o la connexió amb el rellotge.")}
    }
}

#if os(iOS)
private struct StudioWeb:UIViewRepresentable {
    let controller:StudioController
    func makeCoordinator()->StudioController {controller}
    func makeUIView(context:Context)->WKWebView {controller.attach()}
    func updateUIView(_ uiView:WKWebView,context:Context) {}
    static func dismantleUIView(_ uiView:WKWebView,coordinator:StudioController){coordinator.detach()}
}
#else
private struct StudioWeb:NSViewRepresentable {
    let controller:StudioController
    func makeCoordinator()->StudioController {controller}
    func makeNSView(context:Context)->WKWebView {controller.attach()}
    func updateNSView(_ nsView:WKWebView,context:Context) {}
    static func dismantleNSView(_ nsView:WKWebView,coordinator:StudioController){coordinator.detach()}
}
#endif

struct Workshop:View {
    @StateObject private var engine:StudioController
    @State private var discardHome=false
    @Environment(\.dismiss) private var dismiss
    init(store:Pocket,tab:String){
        _engine=StateObject(wrappedValue:StudioController(channel:store.watch,directory:store.root,profile:store.library.profile,tab:tab))
    }
    var body:some View {
        VStack(spacing:0){
            HStack{
                Text("Taller de la Mica").font(.title2.bold())
                Spacer()
                Button("Fet"){
                    if engine.pendingEdits {discardHome=true} else {dismiss()}
                }.buttonStyle(.plain).foregroundStyle(Paint.mint).padding(10)
            }.padding(.horizontal,18).padding(.top,7)
            if engine.failure.isEmpty {StudioWeb(controller:engine)}
            else {Text(engine.failure).foregroundStyle(Paint.warm).padding();Spacer()}
        }
        .background(Color(red:16/255,green:22/255,blue:23/255))
        .preferredColorScheme(.dark)
        #if os(macOS)
        .frame(minWidth:380,idealWidth:520,maxWidth:720,minHeight:460,idealHeight:720,maxHeight:940)
        #endif
        .interactiveDismissDisabled(engine.pendingEdits)
        .alert("Tanca el Taller?",isPresented:$discardHome){
            Button("Continua editant",role:.cancel){}
            Button("Descarta",role:.destructive){dismiss()}
        } message:{
            Text("Es perdran els canvis que encara no hagis desat al rellotge.")
        }
        .alert("Crea una proposta amb IA?",isPresented:$engine.promptVisible){
            Button("Cancel·la",role:.cancel){engine.confirmDesign(false)}
            Button("Continua"){engine.confirmDesign(true)}
        } message:{
            Text("Comparteix la descripció i les opcions de disseny amb \(engine.profile.provider.rawValue). Pocket no hi afegeix fotos, converses ni notes. Un agent remot pot tenir historial o eines propis.")
        }
        .fileExporter(isPresented:$engine.exporting,item:engine.file,contentTypes:[engine.file?.type ?? .micaPet],
                      defaultFilename:engine.file?.name,onCompletion:{result in
            switch result {case .success:engine.finishExport(true);case .failure:engine.finishExport(false)}
        },onCancellation:{engine.finishExport(false)})
    }
}
