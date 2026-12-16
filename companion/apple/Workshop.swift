import SwiftUI
import UniformTypeIdentifiers
import WebKit

extension UTType {
    static let micaPet=UTType(exportedAs:"cat.micaos.micapet",conformingTo:.data)
}

struct PetFile:Transferable {
    let name:String,bytes:Data
    static var transferRepresentation:some TransferRepresentation {
        DataRepresentation(exportedContentType:.micaPet){item in item.bytes}
    }
    static func validate(_ encoded:String,id:String)throws->Data {
        let invalid=PocketError("Aquesta mascota no és vàlida.")
        guard encoded.utf8.count<=69000,let data=Data(base64Encoded:encoded),
              data.count==40094 || data.count==51326,data.prefix(4)==Data("MPX1".utf8),
              Int(data[4])*702+80==data.count,data[5]<4,(1...24).contains(data[6]),data[7]==0 else {throw invalid}
        var crc=CRC32()
        crc.update(data)
        guard crc.hex==id else {throw invalid}
        return data
    }
}

// One file per design, stored separately from the chat and voice library.
actor PetShelf {
    let root:URL
    init(_ directory:URL){root=directory.appendingPathComponent("mascotes",isDirectory:true)}
    private func identifier(_ s:String)->Bool {s.utf8.count==8 && s.utf8.allSatisfy{(48...57).contains($0)||(97...102).contains($0)}}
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
        guard let id=message["id"] as? String,identifier(id) else {throw invalid}
        // FileManager may enumerate relative URLs on macOS. Match the validated basename.
        let match=files.first{$0.lastPathComponent==id}
        let url=root.appendingPathComponent(id)
        if op=="del" {
            if let match {try fm.removeItem(at:match)}
            return Data("true".utf8)
        }
        if op=="read" {
            guard let match,let count=try match.resourceValues(forKeys:[.fileSizeKey]).fileSize,
                  count<=75000 else {throw invalid}
            let raw=try Data(contentsOf:match)
            guard let value=try JSONSerialization.jsonObject(with:raw) as? [String:Any],
                  let bytes=value["payload"] as? String else {throw invalid}
            _=try PetFile.validate(bytes,id:id)
            return raw
        }
        guard op=="put",files.count<8 || match != nil,
              let value=message["value"] as? [String:Any],let body=value["payload"] as? String else {throw invalid}
        _=try PetFile.validate(body,id:id)
        let raw=try JSONSerialization.data(withJSONObject:value,options:.withoutEscapingSlashes)
        guard raw.count<=75000 else {throw invalid}
        #if os(iOS)
        try raw.write(to:url,options:[.atomic,.completeFileProtection])
        #else
        try raw.write(to:url,options:.atomic)
        #endif
        guard try Data(contentsOf:url)==raw else {throw invalid}
        return Data("true".utf8)
    }
}

@MainActor final class StudioController:NSObject,ObservableObject,WKScriptMessageHandler,WKNavigationDelegate,WKUIDelegate,StudioEndpoint {
    let channel:any StudioChannel
    let profile:Profile
    let shelf:PetShelf
    @Published var file:PetFile?
    @Published var exporting=false
    @Published var promptVisible=false
    @Published var failure=""
    private var exportKey:Int?
    private var idea:(Int,String)?
    private var generation:Task<Void,Never>?
    private weak var browser:WKWebView?
    private var transaction="",opened=false
    private var watch:UUID?
    init(channel:any StudioChannel,directory:URL,profile:Profile){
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
        transaction="";watch=nil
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
        watch=peer;transaction=""
        post(["type":"link","connected":peer != nil])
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
              "?+:=-MX".utf8.contains(data[1]) else {throw invalid}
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
        else {reject(key,"La mascota no s’ha exportat.")}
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
              message.webView===browser,opened,let raw=message.body as? String,raw.utf8.count<=80000 else {return}
        let packet=Data(raw.utf8)
        guard let item=try? JSONSerialization.jsonObject(with:packet) as? [String:Any],
              let key=item["key"] as? Int,key>0,let action=item["action"] as? String else {return}
        do {
            switch action {
            case "ready":
                watch=channel.peer
                ok(key,["connected":watch != nil,"tab":"pets","ai":profile.provider != .none,"provider":profile.provider.rawValue])
            case "send":try send(item["frame"] as? String ?? "",key:key)
            case "changed":
                if channel.studio===self,watch != nil,channel.peer==watch {channel.studioUpdated()}
                ok(key)
            case "library":
                Task { [weak self,shelf] in
                    do {
                        let data=try await shelf.request(packet)
                        let result=try JSONSerialization.jsonObject(with:data,options:.fragmentsAllowed)
                        self?.ok(key,result)
                    } catch { self?.reject(key,"No s’ha pogut accedir a la col·lecció. Comprova l’espai del dispositiu.") }
                }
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
    @Environment(\.dismiss) private var dismiss
    init(store:Pocket){
        _engine=StateObject(wrappedValue:StudioController(channel:store.watch,directory:store.root,profile:store.library.profile))
    }
    var body:some View {
        VStack(spacing:0){
            HStack{
                Text("Apps i mascotes").font(.title2.bold())
                Spacer()
                Button("Fet"){dismiss()}.buttonStyle(.plain).foregroundStyle(Paint.mint).padding(10)
            }.padding(.horizontal,18).padding(.top,7)
            if engine.failure.isEmpty {StudioWeb(controller:engine)}
            else {Text(engine.failure).foregroundStyle(Paint.warm).padding();Spacer()}
        }
        .background(Color(red:16/255,green:22/255,blue:23/255))
        .preferredColorScheme(.dark)
        #if os(macOS)
        .frame(minWidth:380,idealWidth:520,maxWidth:720,minHeight:460,idealHeight:720,maxHeight:940)
        #endif
        .alert("Crea una proposta amb IA?",isPresented:$engine.promptVisible){
            Button("Cancel·la",role:.cancel){engine.confirmDesign(false)}
            Button("Continua"){engine.confirmDesign(true)}
        } message:{
            Text("Comparteix la descripció i les opcions de disseny amb \(engine.profile.provider.rawValue). Pocket no hi afegeix fotos, converses ni notes. Un agent remot pot tenir historial o eines propis.")
        }
        .fileExporter(isPresented:$engine.exporting,item:engine.file,contentTypes:[.micaPet],
                      defaultFilename:engine.file?.name,onCompletion:{result in
            switch result {case .success:engine.finishExport(true);case .failure:engine.finishExport(false)}
        },onCancellation:{engine.finishExport(false)})
    }
}
