import SwiftUI
#if os(watchOS)
import WatchKit

@main struct MicaWrist:App {
    @StateObject private var bridge=WristLink.shared
    var body:some Scene {
        WindowGroup { WristHome().environmentObject(bridge) }
    }
}

private struct WristHome:View {
    @EnvironmentObject private var bridge:WristLink
    @Environment(\.scenePhase) private var phase
    @Environment(\.isLuminanceReduced) private var dim
    @Environment(\.accessibilityReduceMotion) private var reduced
    @AppStorage("mica.rest.optedIn") private var health=false
    @AppStorage("mica.warmth") private var warmth=0.25
    @StateObject private var rest=RestReader()
    @State private var life=WristLife()
    @State private var crown=50.0
    @State private var settings=false
    @State private var draft=Appearance()
    @State private var lastTouch=Date.distantPast
    @FocusState private var focused:Bool

    private func interact(_ stroke:Bool){
        guard phase == .active,!dim,!settings else {return}
        let now=Date()
        if now.timeIntervalSince(lastTouch)>0.42 && !stroke {WKInterfaceDevice.current().play(.click)}
        life.interact(now,stroke:stroke)
        lastTouch=now
    }
    private func save(_ choice:Appearance){
        guard let packet=choice.packet else {return}
        bridge.style=choice
        UserDefaults.standard.set(packet,forKey:"mica.wrist.appearance")
        settings=false
    }
    private func edit(){
        draft=bridge.style
        settings=true
    }
    var body:some View {
        let a=bridge.style
        let still=dim || reduced || phase != .active || settings
        TimelineView(.animation(minimumInterval:still ? 60:1/15.0,paused:settings)) { context in
            WristFace(appearance:a,time:context.date,motion:life.read(context.date,rest:rest.cue,quiet:still),dim:dim)
        }
        .contentShape(Rectangle())
        .focusable().focused($focused)
        .digitalCrownRotation($crown,from:0,through:100,by:1,sensitivity:.medium,isContinuous:true,isHapticFeedbackEnabled:true)
        .onChange(of:crown){ _,_ in interact(true) }
        .onTapGesture{interact(false)}
        .onLongPressGesture(minimumDuration:0.65){edit()}
        .simultaneousGesture(DragGesture(minimumDistance:6).onChanged{ _ in interact(true) })
        .accessibilityAddTraits(.isButton)
        .accessibilityAction{interact(false)}
        .accessibilityAction(named:Text(a.localized("Settings","Ajustes","Ajustos","Impostazioni"))){edit()}
        .accessibilityHint(a.localized("Hold for settings.","Mantén pulsado para ajustar.","Mantén premut per obrir els ajustos.","Tieni premuto per le impostazioni."))
        .sheet(isPresented:$settings,onDismiss:{focused=true}) {
            WristOptions(draft:$draft,health:$health,reader:rest,save:save)
        }
        .onAppear{life.disposition=max(0,min(1,warmth));focused=true}
        .onChange(of:phase,initial:true){ _,next in
            if next != .active {warmth=life.disposition}
            if next == .background {rest.reset()}
            if next == .active && health {rest.refresh(ask:false)}
        }
        .onChange(of:health) { _,enabled in
            if enabled {rest.refresh(ask:true)} else {rest.reset()}
        }
    }
}
#endif

struct WristOptions:View {
    @Binding var draft:Appearance
    @Binding var health:Bool
    @ObservedObject var reader:RestReader
    let save:(Appearance)->Void

    var body:some View {
        let a=draft
        List {
            TextField(a.localized("Name","Nombre","Nom","Nome"),text:$draft.name)
            Picker(a.localized("Language","Idioma","Idioma","Lingua"),selection:$draft.language) {
                Text("English").tag(0);Text("Castellano").tag(1)
                Text("Català").tag(2);Text("Italiano").tag(3)
            }
            Picker(a.localized("Color","Color","Color","Colore"),selection:$draft.color) {
                ForEach(Appearance.palette.indices,id:\.self){ i in
                    Circle().fill(Appearance(color:i).ink).frame(width:24,height:24)
                        .accessibilityLabel(Appearance.palette[i]).tag(i)
                }
            }
            Toggle(a.localized("Pixels","Píxeles","Píxels","Pixel"),isOn:$draft.pixel)
            if reader.available {
                Toggle(a.localized("Follow sleep","Sigue el sueño","Segueix el son","Segui il sonno"),isOn:$health)
                Text(a.localized("Read sleep for the animation only. Stays on this watch.",
                                 "Lee el sueño solo para la animación. Se queda en el reloj.",
                                 "Llegeix el son per a l’animació. Es queda al rellotge.",
                                 "Legge il sonno solo per l’animazione. Resta sull’orologio.")).font(.footnote)
                if reader.checking {ProgressView()}
                if reader.empty && health {
                    Text(a.localized("No sleep data available.","No hay datos de sueño.","Sense dades de son.","Nessun dato sul sonno.")).font(.footnote)
                    Button(a.localized("Retry","Reintenta","Torna-hi","Riprova")){reader.refresh(ask:true)}
                }
            }
            Button(a.localized("Save","Guardar","Desa","Salva")){save(draft)}.disabled(draft.packet==nil)
            if draft.packet==nil {
                Text(a.localized("Try a shorter name without emoji.","Prueba un nombre corto sin emojis.",
                               "Prova un nom curt sense emojis.","Prova un nome breve senza emoji.")).font(.footnote)
            }
        }
        .tint(a.ink)
    }
}
