import SwiftUI

struct CharacterStage:View {
    @ObservedObject var store:Pocket
    @StateObject private var scene:Stage
    @Environment(\.accessibilityReduceMotion) private var reduced
    @Environment(\.scenePhase) private var phase
    @State private var pressed=false
    @State private var reply=""
    private let title:String

    init(store:Pocket,appearance:Appearance){
        self.store=store
        title=appearance.name
        _scene=StateObject(wrappedValue:Stage(appearance))
    }
    private var mode:Sculpture.Mode {
        if store.playingReply {return .talking}
        if store.capture == .question || store.watch.listening {return .listening}
        return store.busy ? .thinking:.resting
    }
    private func close(){
        scene.leaveCamera()
        if pressed || store.capture == .question {store.stopCapture(discard:true)}
        pressed=false
        store.showStage=false
    }
    private var toolbar:some View {
        HStack(spacing:16) {
            Button(action:close){Image(systemName:"xmark").frame(width:44,height:44).background(Paint.card,in:Circle())}
                .accessibilityLabel("Tanca")
            Text(title).font(.system(.title2,design:.rounded,weight:.semibold)).lineLimit(1)
            Spacer()
            if scene.supported {
                Button {if scene.augmented {scene.leaveCamera()} else {scene.camera()}} label:{
                    Label(scene.augmented ? "Sense càmera":"A la taula",systemImage:scene.augmented ? "cube":"arkit")
                        .padding(.horizontal,15).frame(minHeight:44).background(Paint.card,in:Capsule())
                }.disabled(scene.pending || store.capture != nil)
            }
        }.buttonStyle(.plain)
    }
    private var sculpture:some View {
        ZStack(alignment:.bottom){
            StageSurface(owner:scene,camera:scene.augmented,mode:mode,reduced:reduced)
                .id(scene.augmented)
                .allowsHitTesting(false)
                .frame(maxWidth:.infinity,maxHeight:.infinity)
            Color.clear.contentShape(Rectangle())
                .gesture(SpatialTapGesture().onEnded{ scene.tap($0.location) })
                .simultaneousGesture(DragGesture(minimumDistance:6)
                    .onChanged{scene.spin($0.translation.width)}.onEnded{_ in scene.endSpin()})
                .simultaneousGesture(MagnifyGesture()
                    .onChanged{scene.zoom($0.magnification)}.onEnded{_ in scene.endZoom()})
                .accessibilityElement(children:.ignore).accessibilityLabel(title+", model 3D")
                .accessibilityAddTraits(.isButton).accessibilityAction{scene.model.stroke()}
                .accessibilityAdjustableAction { direction in
                    scene.spin(direction == .increment ? 24 : -24)
                    scene.endSpin()
                }
            if !scene.tip.isEmpty {
                Text(scene.tip).font(.callout).padding(10).background(Paint.base.opacity(0.9),in:RoundedRectangle(cornerRadius:15))
                    .padding(12).allowsHitTesting(false)
            }
        }.clipShape(RoundedRectangle(cornerRadius:28))
    }
    private var voice:some View {
        VStack(spacing:10){
            if store.busy || store.playingReply {
                Button {store.cancel();store.stopPlayback()} label:{Label("Atura",systemImage:"stop.fill")}
                    .buttonStyle(PocketButton(color:Paint.warm))
            } else if store.capture == nil || pressed {
                HStack {
                    Label(pressed ? "Deixa anar per enviar" : "Mantén per parlar",systemImage:pressed ? "waveform":"mic.fill")
                        .font(.system(.body,design:.rounded,weight:.semibold)).frame(maxWidth:.infinity,minHeight:52)
                        .foregroundStyle(Paint.base).background(pressed ? Paint.warm:Paint.mint,in:Capsule())
                        .contentShape(Capsule())
                        .gesture(DragGesture(minimumDistance:0).onChanged{ _ in
                            if !pressed && store.capture==nil && !store.busy {
                                reply="";pressed=true
                                store.startCapture(.question)
                            }
                        }.onEnded{ value in
                            guard pressed else {return}
                            pressed=false
                            store.stopCapture(discard:value.translation.height < -65 || store.capture != .question)
                        })
                        .accessibilityAddTraits(.isButton).accessibilityLabel("Parla amb la Mica")
                        .accessibilityAction{store.startCapture(.question)}
                    if !pressed {
                        Button {reply="";store.startCapture(.question)} label:{
                            Image(systemName:"hand.tap").frame(width:52,height:52).background(Paint.card,in:Circle())
                        }.buttonStyle(.plain).accessibilityLabel("Grava i envia en dos tocs")
                    }
                }
                Text(pressed ? "Llisca amunt per descartar." : store.library.profile.provider == .none ?
                       "Ordres locals i dictat. L’àudio i la imatge es queden aquí." :
                       "El text va a "+store.library.profile.provider.rawValue+". L’àudio i la imatge es queden aquí.")
                    .font(.caption).foregroundStyle(Paint.muted).multilineTextAlignment(.center)
            }
        }.frame(maxWidth:580)
    }
    var body:some View {
        VStack(spacing:12){
            toolbar
            sculpture
            if !store.status.isEmpty {Text(store.status).foregroundStyle(Paint.warm).font(.callout)}
            if !reply.isEmpty {
                ScrollView {Text(reply).textSelection(.enabled).frame(maxWidth:.infinity,alignment:.leading)}
                    .frame(maxWidth:580,maxHeight:100)
            }
            voice
        }
        .padding(16).background(Paint.base)
        .onChange(of:store.library.turns.last?.id){ _,_ in
            if let last=store.library.turns.last,last.role=="assistant" {
                reply=store.localResult.isEmpty ? last.content : store.localResult
            }
        }
        .onChange(of:store.localResult){ _,value in if !value.isEmpty {reply=value} }
        .onChange(of:phase){ _,new in
            if new == .background {pressed=false;scene.leaveCamera()}
        }
        .onDisappear{scene.leaveCamera()}
    }
}
