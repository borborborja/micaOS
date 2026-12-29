import SwiftUI
import UniformTypeIdentifiers

struct PocketView:View {
    @ObservedObject var store:Pocket
    @Environment(\.scenePhase) private var phase
    @State private var portrait:PetFile?
    private var mode:Int {store.watch.listening || store.capture != nil ? 1:store.playingReply ? 3:store.busy ? 2:0}
    private var header:some View {
        HStack {
            if let portrait,store.tab != 0 {
                PocketPortrait(pet:portrait,mode:mode).frame(width:42,height:46)
            }
            Text(["Mica Pocket","Conversa","Notes de veu","El meu dia","Ajustos"][store.tab])
                .font(.system(size:26,weight:.semibold,design:.rounded))
            Spacer()
            HStack(spacing:6) {
                Circle().fill(store.watch.connected ? Paint.mint : Paint.muted).frame(width:8,height:8)
                Text(store.watch.connected ? "Connectada":"Sense enllaç").font(.caption).foregroundStyle(Paint.muted)
            }
        }
        .padding(.bottom,5)
    }
    private var page:some View {
        ScrollView {
            VStack(alignment:.leading,spacing:15) {
                header
                switch store.tab {
                case 0:Home(store:store,portrait:$portrait,mode:mode)
                case 1:Chat(store:store)
                case 2:Notes(store:store)
                case 3:Today(store:store)
                default:SettingsPane(store:store)
                }
                if !store.status.isEmpty && store.tab != 1 {
                    Text(store.status).foregroundStyle(Paint.warm).textSelection(.enabled).font(.callout)
                }
                if store.busy && store.tab != 1 {
                    Button("Atura",action:{store.cancel()}).buttonStyle(PocketButton(color:Paint.warm,bright:false))
                }
            }.frame(maxWidth:620).padding(.horizontal,18).padding(.vertical,24).id(store.tab)
        }.frame(maxWidth:.infinity,maxHeight:.infinity)
    }
    var body:some View {
        GeometryReader { area in
            if store.showStage {
                CharacterStage(store:store,appearance:store.character)
            } else if area.size.width>=730 {
                HStack(spacing:0) {
                    VStack(alignment:.leading,spacing:26) {
                        HStack(spacing:6) {
                            if let portrait {PocketPortrait(pet:portrait,mode:mode).frame(width:44,height:47)}
                            else {Seed().frame(width:44,height:44)}
                            Text("micaOS").font(.system(size:19,weight:.semibold,design:.rounded))
                        }
                        NavigationStrip(pane:$store.tab,wide:true)
                        Spacer()
                        Text(store.library.profile.provider.rawValue)
                            .foregroundStyle(Paint.muted).font(.callout).padding(.leading,12)
                    }.padding(.horizontal,13).padding(.vertical,24).frame(width:180).background(Paint.rail)
                    page
                }
            } else {
                VStack(spacing:0) {
                    page
                    NavigationStrip(pane:$store.tab,wide:false).padding(7).background(Paint.rail)
                }
            }
        }
        .foregroundStyle(Paint.cream).background(Paint.base.ignoresSafeArea())
        .safeAreaInset(edge:.top) {
            if let source=store.capture { RecordingStrip(store:store,mode:source) }
        }
        .tint(Paint.mint).preferredColorScheme(.dark)
        .alert("Mica Pocket",isPresented:Binding(get:{ !store.error.isEmpty },set:{ if !$0 { store.error="" } })) {
            Button("D’acord",role:.cancel){}
        } message:{Text(store.error)}
        .alert(store.prompt.map{["S":"Afegeix a la compra","D":"Escriu al diari","M":"Desa a la memòria local","E":"Prepara una cita","R":"Crea un recordatori"][$0.kind] ?? "Confirma"} ?? "Confirma",isPresented:Binding(get:{store.prompt != nil},set:{_ in}),presenting:store.prompt){ action in
            Button("Confirma"){store.decide(action.id+"+",fromWatch:false)}
            Button("Cancel·la",role:.cancel){store.decide(action.id+"-",fromWatch:false)}
        } message:{ Text($0.value) }
        .alert(item:$store.review) { item in
            Alert(title:Text(item.summary ? "Resumeix aquesta nota?" : "Consulta les notes triades?"),
                  message:Text(item.details),primaryButton:.default(Text("Continua")){store.performReview(item)},
                  secondaryButton:.cancel(Text("Cancel·la")))
        }
        .task {portrait=await PetShelf(store.root).selected()}
        .onChange(of:store.watch.appearance) { _,next in if let next {store.library.style=next.packet} }
        .onChange(of:phase) { _,value in
            if value == .background {store.background()}
            else if value == .active {store.schedule.resume()}
            else {store.save()}
        }
    }
}

private struct RecordingStrip:View {
    @ObservedObject var store:Pocket
    let mode:Pocket.Capture
    var body:some View {
        VStack(spacing:8) {
            HStack {
                Circle().fill(Paint.warm).frame(width:9,height:9)
                Text(String(format:"%02d:%02d",store.elapsed/60,store.elapsed%60)).monospacedDigit()
                Spacer()
                Text(mode == .note ? "Nota · \(store.bookmarks.count) marques" : "Pregunta · màxim 24 s")
            }
            HStack {
                if mode == .note {
                    Button("Marca"){store.markCapture()}.buttonStyle(PocketButton(color:Paint.lavender,bright:false))
                } else {
                    Button("Descarta"){store.stopCapture(discard:true)}.buttonStyle(PocketButton(bright:false))
                }
                Button(mode == .note ? "Desa i atura":"Envia"){store.stopCapture()}.buttonStyle(PocketButton())
            }
        }.foregroundStyle(Paint.cream).frame(maxWidth:580).padding(15)
            .frame(maxWidth:.infinity).background(Paint.card)
    }
}
private struct Home:View {
    @ObservedObject var store:Pocket
    @Binding var portrait:PetFile?
    let mode:Int
    private enum WorkshopTab:String,Identifiable {
        case arrange,pets,wifi
        var id:String { rawValue }
    }
    @State private var workshopTab:WorkshopTab?
    var body:some View {
        let w=store.watch
        VStack(spacing:11) {
            ZStack {
                Circle().stroke(Paint.mint.opacity(0.13),lineWidth:1).frame(width:189,height:189)
                Circle().stroke(Paint.mint.opacity(0.18),lineWidth:1).frame(width:156,height:156)
                if let portrait {
                    PocketPortrait(pet:portrait,mode:mode).frame(width:144,height:156)
                } else {
                    Seed(talking:w.listening || store.speaking,pixel:store.character.pixel,tint:store.character.ink).frame(width:150,height:150)
                }
                Circle().fill(Paint.warm).frame(width:7,height:7).offset(x:73,y:-60)
            }
            if let portrait {
                Text(portrait.name).font(.system(size:25,weight:.semibold,design:.rounded))
                Text("Mou el dit o toca’m per saltar.").font(.callout).foregroundStyle(Paint.muted)
                if w.connected {Text("Rellotge · "+(w.appearance?.name ?? "Mica")).font(.headline)}
            } else {
                Text(w.connected ? "Hola, "+(w.appearance?.name ?? "Mica") : "Connecta la Mica").font(.system(size:25,weight:.medium,design:.rounded))
            }
            Text(w.state).font(.callout).foregroundStyle(Paint.muted).multilineTextAlignment(.center)
            if w.connecting || w.scanning {ProgressView().controlSize(.small)}
            if !w.connected && !w.connecting {
                Toggle("Recupera l’enllaç si es perd el senyal",isOn:Binding(get:{w.automaticReconnect},set:{w.automaticReconnect=$0}))
                    .toggleStyle(.switch).font(.callout)
            }
            ForEach(w.peers) { peer in
                Button("micaOS · "+String(peer.id.uuidString.prefix(6))+" · \(peer.rssi) dBm") {w.connect(peer)}
                    .buttonStyle(PocketButton(color:Paint.lavender,bright:false))
            }
            Button {if w.connected || w.connecting || w.scanning {w.disconnect()} else {w.scan()} } label:{
                Text(w.connected ? "Desconnecta" : w.scanning || w.connecting ? "Cancel·la" : "Cerca per Bluetooth")
            }.buttonStyle(PocketButton(bright:!w.connected)).padding(.top,5)
        }.frame(maxWidth:.infinity).padding(22)
            .background(LinearGradient(colors:[Paint.card,Paint.rail],startPoint:.topLeading,endPoint:.bottomTrailing),
                        in:RoundedRectangle(cornerRadius:34))
        Button {workshopTab = .arrange} label:{
            Label("Ordena l’inici",systemImage:"rectangle.stack")
        }.buttonStyle(PocketButton(bright:w.connected))
        Button {workshopTab = .wifi} label:{
            Label("Xarxes Wi-Fi",systemImage:"wifi")
        }.buttonStyle(PocketButton(bright:false))
        Button {workshopTab = .pets} label:{
            Label("Apps i mascotes",systemImage:"square.grid.2x2")
        }.buttonStyle(PocketButton(bright:false)).sheet(item:$workshopTab,onDismiss:{
            Task {portrait=await PetShelf(store.root).selected()}
        }) {tab in Workshop(store:store,tab:tab.rawValue)}
        Button {store.showStage=true} label:{
            Label("Parla amb la Mica en 3D",systemImage:"cube")
        }.buttonStyle(PocketButton(color:Paint.lavender,bright:false)).disabled(store.capture != nil)
        SectionPanel(w.connected ? "Parla des del rellotge":"Primer enllaç") {
            if w.connected {
                Text("Obre l’assistent de la Mica. Mantén premuda la cara mentre parles i deixa-la anar per enviar la pregunta.").foregroundStyle(Paint.muted)
                Button("Sincronitza l’hora"){w.enqueue("T\(Int(Date().timeIntervalSince1970))")}.buttonStyle(PocketButton(bright:false))
            } else {
                Label("Obre Apps › Bluetooth a la Mica.",systemImage:"1.circle")
                Label("Activa l’enllaç i tria el rellotge aquí.",systemImage:"2.circle")
                Label("Introdueix el PIN que mostra la pantalla.",systemImage:"3.circle")
            }
        }
        if w.connected || w.wake.paired {WakePanel(wake:w.wake)}
        if !w.connected {
            LocalCharacter(store:store)
        }
        #if os(iOS)
        WatchTransport(appearance:store.character)
        #endif
        if w.connected {
            CharacterEditor(watch:w)
            SectionPanel("Temps al rellotge","Durant aquesta connexió, envia les coordenades del municipi que has triat a la Mica a Open-Meteo. No cal accedir a la ubicació del telèfon.") {
                Toggle("Activa la previsió",isOn:Binding(get:{w.weatherAllowed},set:{w.permitWeather($0)})).toggleStyle(.switch)
                if !w.weatherStatus.isEmpty {Text(w.weatherStatus).foregroundStyle(Paint.muted).font(.callout)}
                Link("Dades d’Open-Meteo",destination:URL(string:"https://open-meteo.com/")!)
            }
        }
        Button {store.tab=4} label:{
            HStack {
                Label(store.library.profile.provider.rawValue,systemImage:"sparkles")
                Spacer()
                Text("Assistent").foregroundStyle(Paint.muted)
                Image(systemName:"chevron.right")
            }.padding(17).background(Paint.card,in:RoundedRectangle(cornerRadius:19))
        }.buttonStyle(.plain)
    }
}

private struct WakePanel:View {
    @ObservedObject var wake:WakeSync
    @State private var unlink=false
    @State private var instant=Date()
    @State private var editing:Bool?
    @State private var drop:WakeEvent?
    @State private var revision:UInt32=0
    private var mode:Binding<WakeMode>{Binding(get:{wake.mode},set:{choice in Task{await wake.select(choice)}})}
    private var valid:Bool {wake.online && !wake.busy}
    private func edit(_ one:Bool,_ plan:WakePlan){
        revision=plan.revision
        if one{instant=Date().addingTimeInterval(300)}
        else{instant=plan.calendar.date(bySettingHour:plan.minute/60,minute:plan.minute%60,second:0,of:Date()) ?? Date()}
        editing=one
    }
    private func save(_ one:Bool,_ plan:WakePlan){
        let t=plan.calendar.dateComponents([.hour,.minute],from:instant)
        let minutes=(t.hour ?? 0)*60+(t.minute ?? 0)
        wake.edit(one ? "+\(minutes)":"=\(minutes),1",revision:revision)
        editing=nil
    }
    @ViewBuilder private func schedule(_ plan:WakePlan)->some View {
        Text("Hora del rellotge · "+plan.zone.identifier).font(.caption.monospaced()).foregroundStyle(Paint.muted)
        HStack {
            Text(plan.hour).font(.system(.title,design:.rounded,weight:.semibold)).monospacedDigit()
            Spacer()
            Toggle("Cada dia",isOn:Binding(get:{plan.enabled},set:{wake.edit("=\(plan.minute),"+($0 ? "1":"0"),revision:plan.revision)}))
                .toggleStyle(.switch).disabled(!valid)
        }
        if valid {
            HStack {
                Button("Canvia l’hora"){edit(false,plan)}.buttonStyle(PocketButton(bright:false))
                Button("+ Un cop"){edit(true,plan)}.buttonStyle(PocketButton())
            }
            if let one=editing {
                DatePicker(one ? "Un cop":"Cada dia",selection:$instant,displayedComponents:.hourAndMinute)
                    .environment(\.timeZone,plan.zone).environment(\.locale,Locale(identifier:"ca_ES"))
                HStack{
                    Button("Cancel·la"){editing=nil}.buttonStyle(PocketButton(bright:false))
                    Button(one ? "Afegeix":"Desa i activa"){save(one,plan)}.buttonStyle(PocketButton())
                }
            }
        }
        ForEach(1..<8,id:\.self){ i in
            if plan.at[i]>0 {
                HStack {
                    Text((i==7 ? "Ajornada · ":"Un cop · ")+plan.label(plan.at[i])).monospacedDigit()
                    Spacer()
                    Button("Esborra",systemImage:"trash"){
                        drop=WakeEvent(i,plan.at[i]);revision=plan.revision
                    }.labelStyle(.iconOnly).disabled(!valid)
                }
            }
        }
        Picker("So al rellotge",selection:Binding(get:{plan.sound},set:{wake.edit("~\($0)",revision:plan.revision)})){
            ForEach(WakePlan.sounds.indices,id:\.self){i in Text(WakePlan.sounds[i]).tag(i)}
        }.pickerStyle(.menu).disabled(!valid)
        Picker("A Pocket",selection:mode){
            ForEach(WakeMode.choices){value in Text(value.rawValue).tag(value)}
        }.pickerStyle(.menu)
        if wake.mode != .watch {
            Text("Pocket prepara els pròxims 14 dies. En obrir l’app i en sincronitzar es renoven. El sistema gestiona el so i la vibració.")
                .font(.callout).foregroundStyle(Paint.muted)
            if wake.mode != .alarm {
                Text("Els avisos locals segueixen el mode de concentració del sistema.").font(.callout).foregroundStyle(Paint.warm)
            }
        }
        TimelineView(.periodic(from:Date(),by:1)){time in
            let now=Int(time.date.timeIntervalSince1970)
            if let event=wake.events.first(where:{$0.time<=now && now-$0.time<60}){
                HStack{
                    Button("Atura"){wake.finish(event,later:false)}.buttonStyle(PocketButton())
                    Button("+ 5 min"){wake.finish(event,later:true)}.buttonStyle(PocketButton(bright:false))
                }
            }
        }
    }
    var body:some View {
        SectionPanel("Alarmes compartides","Per aturar-les als dos dispositius, mantén l’enllaç Bluetooth. Si es perd, cada dispositiu conserva els horaris desats.") {
            if !wake.notice.isEmpty {Text(wake.notice).foregroundStyle(Paint.mint)}
            if !wake.warning.isEmpty {Text(wake.warning).foregroundStyle(Paint.warm)}
            if let plan=wake.plan {
                if !wake.online{
                    Text("Última còpia desada. Connecta la mateixa Mica per editar les alarmes.").font(.callout).foregroundStyle(Paint.warm)
                    Button("Sincronitza"){wake.connect()}.buttonStyle(PocketButton(bright:false)).disabled(wake.busy)
                }
                schedule(plan)
                Button("Desvincula les alarmes"){unlink=true}.buttonStyle(PocketButton(color:Paint.warm,bright:false))
            } else {
                Text("Comparteix només les alarmes de Mica i Pocket. Les de l’app Rellotge d’Apple són independents.").font(.callout)
                Button("Vincula les alarmes"){wake.pair()}.buttonStyle(PocketButton()).disabled(wake.busy)
            }
        }
        .confirmationDialog("Desvincula les alarmes?",isPresented:$unlink,titleVisibility:.visible) {
            Button("Esborra els horaris de Pocket",role:.destructive){wake.unlink()}
        } message:{Text("Es conservaran les alarmes del rellotge.")}
        .confirmationDialog("Esborra l’alarma dels dos dispositius?",isPresented:Binding(get:{drop != nil},set:{if !$0{drop=nil}}),titleVisibility:.visible,presenting:drop){item in
            Button("Esborra",role:.destructive){wake.edit("x"+item.id,revision:revision)}
        }
    }
}

private struct LocalCharacter:View {
    @ObservedObject var store:Pocket
    @State private var draft=Appearance()
    var body:some View {
        DisclosureGroup("Personalitza la Mica de Pocket") {
            VStack(alignment:.leading,spacing:12) {
                TextField("Nom",text:$draft.name).entry()
                Picker("Color",selection:$draft.color) {
                    ForEach(Appearance.palette.indices,id:\.self) {n in Text(Appearance.palette[n]).tag(n)}
                }
                Toggle("Píxels",isOn:$draft.pixel)
                Picker("Idioma del personatge",selection:$draft.language) {
                    Text("English").tag(0);Text("Castellano").tag(1)
                    Text("Català").tag(2);Text("Italiano").tag(3)
                }
                Button("Desa l’aparença a Pocket"){
                    store.library.style=draft.packet
                    store.save()
                }.buttonStyle(PocketButton()).disabled(draft.packet==nil || draft==store.character)
                Text("En connectar la placa s’aplicarà l’aparença que hi tinguis desada.").font(.caption).foregroundStyle(Paint.muted)
            }.padding(.top,12)
        }.padding(16).background(Paint.card,in:RoundedRectangle(cornerRadius:20))
            .onAppear{draft=store.character}
    }
}
#if os(iOS)
private struct WatchTransport:View {
    @EnvironmentObject private var companion:WristLink
    let appearance:Appearance
    var body:some View {
        DisclosureGroup("Mica a l’Apple Watch") {
            VStack(alignment:.leading,spacing:12) {
                Text("Envia el nom, el color, l’estil, l’idioma i l’esfera a l’Apple Watch vinculat. La Mica hi pot viure sense la placa.").font(.callout)
                Button("Envia l’aparença"){companion.send(appearance)}
                    .buttonStyle(PocketButton(bright:false))
                if !companion.status.isEmpty {Text(companion.status).foregroundStyle(Paint.muted).font(.footnote)}
            }.padding(.top,12)
        }.padding(16).background(Paint.card,in:RoundedRectangle(cornerRadius:20))
    }
}
#endif
private struct CharacterEditor:View {
    @ObservedObject var watch:WatchLink
    @State private var draft=Appearance()
    private let colors=["Menta","Préssec","Cel","Corall","Lila"]
    var body:some View {
        SectionPanel("Personalitza la Mica") {
            if watch.appearance != nil {
                HStack(spacing:16) {
                    Seed(pixel:draft.pixel,tint:draft.ink).frame(width:82,height:82)
                    VStack(alignment:.leading,spacing:9) {
                        TextField("Nom",text:$draft.name).entry()
                        Toggle("Píxel",isOn:$draft.pixel).toggleStyle(.switch)
                    }
                }
                HStack(spacing:16) {
                    ForEach(0..<5,id:\.self) { i in
                        Button {
                            draft.color=i
                        } label:{
                            Circle().fill(Appearance(color:i).ink).frame(width:32,height:32)
                                .overlay { if i==draft.color { Image(systemName:"checkmark").bold().foregroundStyle(Paint.base) } }
                        }.buttonStyle(.plain).accessibilityLabel(colors[i])
                    }
                }.padding(.vertical,7)
                Picker("Esfera",selection:$draft.face) {
                    Text("Mica").tag(0);Text("Halo").tag(1);Text("Analògica").tag(2);Text("Matriu").tag(3)
                    Text("Brisa").tag(8);Text("Anells").tag(9)
                    if (4...7).contains(draft.face) {Text("Personalitzada · \(draft.face-3)").tag(draft.face)}
                }.pickerStyle(.menu)
                Picker("Idioma del rellotge",selection:$draft.language) {
                    Text("English").tag(0);Text("Castellano").tag(1);Text("Català").tag(2);Text("Italiano").tag(3)
                }.pickerStyle(.menu)
                if draft.packet==nil {
                    Text("Tria un nom curt amb lletres, números o signes del teclat.").font(.callout).foregroundStyle(Paint.warm)
                }
                Button("Aplica al rellotge"){watch.style(draft)}.buttonStyle(PocketButton())
                    .disabled(draft.packet==nil || watch.confirming || draft==watch.appearance)
            }
            if !watch.styleStatus.isEmpty {Text(watch.styleStatus).foregroundStyle(Paint.muted).font(.callout)}
            Button("Llegeix els ajustos del rellotge"){watch.style()}.buttonStyle(PocketButton(bright:false)).disabled(watch.confirming)
        }.onChange(of:watch.appearance,initial:true) { _,next in if let next {draft=next} }
        .onChange(of:watch.confirming){ _,busy in
            if !busy,let value=watch.appearance,watch.styleStatus.isEmpty { draft=value }
        }
    }
}

private struct Chat:View {
    @ObservedObject var store:Pocket
    @State private var clear=false
    var body:some View {
        HStack {
            Text(store.library.profile.realtime ? "OpenClaw Realtime":store.library.profile.provider.rawValue).foregroundStyle(Paint.mint)
            Spacer()
            if !store.library.turns.isEmpty {Button("Esborra el xat"){clear=true}.buttonStyle(.plain).foregroundStyle(Paint.muted)}
        }.confirmationDialog("Esborrar tot el xat?",isPresented:$clear) {
            Button("Esborra",role:.destructive){store.cancel();store.library.turns=[];store.library.contextStart=0;store.localResult=""}
        }
        if !store.localResult.isEmpty {Text(store.localResult).foregroundStyle(Paint.mint).textSelection(.enabled)}
        if store.library.turns.isEmpty {
            SectionPanel("Què vols saber?",store.library.profile.provider == .none ?
                      "Pots dir «Afegeix llet a la llista de la compra» o «Recorda’m trucar» en local. Tria l’assistent a Ajustos per fer altres consultes." :
                      store.library.profile.realtime ? "Parla des del rellotge o des d’aquí. Per iniciar un xat de text, vincula el perfil d’agent d’OpenClaw." :
                      "Pots parlar des del rellotge o escriure aquí. La memòria es controla des d’El meu dia.") {
                Button("Configura l’assistent"){store.tab=4}.buttonStyle(PocketButton(bright:false))
            }
        }
        ForEach(Array(store.library.turns.enumerated()),id:\.element.id) { index,item in
            if index>0 && index==store.library.contextStart {
                Text("Conversa nova · el context anterior queda en aquest dispositiu").font(.caption).foregroundStyle(Paint.muted)
            }
            let user=item.role=="user"
            Text(user || item.localOnly==true ? AttributedString(item.content) : Readable.display(item.content))
                .textSelection(.enabled).padding(16)
                .foregroundStyle(user ? Paint.base:Paint.cream)
                .background(user ? Paint.mint:Paint.card,in:RoundedRectangle(cornerRadius:21))
                .frame(maxWidth:.infinity,alignment:user ? .trailing:.leading)
            if let sources=item.sources {
                ForEach(sources,id:\.self) { source in
                    if let note=store.library.notes.first(where:{$0.id==source}) {
                        Button {store.selected=source;store.tab=2} label:{
                            Label(note.reference+" "+note.title,systemImage:"waveform")
                                .lineLimit(2).font(.callout)
                        }.buttonStyle(.plain).foregroundStyle(Paint.lavender)
                    } else {Text("Nota eliminada").font(.caption).foregroundStyle(Paint.muted)}
                }
            }
        }
        if !store.status.isEmpty {Text(store.status).font(.callout).foregroundStyle(Paint.warm)}
        if store.library.profile.realtime {
            if store.busy {
                Button("Atura"){store.cancel()}.buttonStyle(PocketButton(bright:false))
            } else {
                Text(store.library.profile.speech ? "Resposta · Veu i text" : "Resposta · Només text")
                    .font(.callout).foregroundStyle(Paint.mint)
                Button("Canvia la resposta a Ajustos"){store.tab=4}.buttonStyle(.plain)
            }
        } else {
          HStack {
            TextField("Pregunta a la Mica",text:$store.message,axis:.vertical).lineLimit(1...7).entry().onSubmit { ask() }
            Button {if store.busy {store.cancel()} else {ask()} } label:{
                Image(systemName:store.busy ? "stop.fill":"arrow.up").font(.title2.bold())
                    .frame(width:46,height:46).background(Paint.mint,in:Circle()).foregroundStyle(Paint.base)
            }.buttonStyle(.plain).accessibilityLabel(store.busy ? "Atura":"Envia")
          }
        }
        if store.playingReply {
            Button("Atura la veu"){store.stopPlayback()}.buttonStyle(PocketButton(bright:false))
        } else if store.capture==nil && !store.busy {
            Button {store.startCapture(.question)} label:{Label("Parla amb la Mica",systemImage:"mic.fill")}
                .buttonStyle(PocketButton(bright:false))
            Text(store.library.profile.realtime ?
                "Toca Envia quan acabis. Al cap de 24 segons s’envia la veu a OpenClaw Realtime a través del pont." :
                "Toca Envia quan acabis. La transcripció es fa aquí. Només s’envia el text a l’assistent triat.")
                .font(.footnote).foregroundStyle(Paint.muted)
        }
    }
    private func ask() {if !store.busy {store.answer(store.message)}}
}

private struct Notes:View {
    @ObservedObject var store:Pocket
    @State private var files=false
    @State private var removal=false
    @State private var question=""
    @State private var selectedNotes:Set<UUID>=[]
    @State private var across=""
    var body:some View {
        if let index=store.library.notes.firstIndex(where:{$0.id==store.selected}) {
            let item=store.library.notes[index]
            Button {store.selected=nil} label:{Label("Biblioteca",systemImage:"chevron.left")}
                .buttonStyle(.plain).foregroundStyle(Paint.mint)
            SectionPanel(item.reference+" · "+item.date.formatted(date:.abbreviated,time:.shortened)) {
                TextField("Nom de la nota",text:$store.library.notes[index].title).entry()
                TextField("Etiquetes",text:$store.library.notes[index].tags).entry()
                HStack {
                    Button(store.playing==item.id ? "Atura":"Reprodueix"){store.audio(item)}
                        .buttonStyle(PocketButton(color:Paint.lavender))
                    ShareLink(item:store.url(item)) {Label("Exporta",systemImage:"square.and.arrow.up")}
                        .buttonStyle(PocketButton(bright:false))
                }
                if !item.marks.isEmpty {
                    ScrollView(.horizontal,showsIndicators:false) {
                        HStack {
                            ForEach(item.marks.split(separator:"\n").compactMap{Int($0)},id:\.self) { mark in
                                Button(String(format:"%02d:%02d",mark/60000,mark/1000%60)) {store.seek(mark)}
                                    .disabled(store.playing != item.id)
                            }
                        }
                    }
                }
            }
            SectionPanel("Transcripció","El dictat utilitza l’idioma d’Ajustos i es processa al dispositiu.") {
                TextEditor(text:$store.library.notes[index].transcript).scrollContentBackground(.hidden).frame(minHeight:110).entry()
                    .onChange(of:item.transcript) { _,_ in
                        if let changed=store.library.notes.firstIndex(where:{$0.id==item.id}) {
                            if store.library.notes[changed].lookup==true { store.allowSearch(item.id,enabled:false) }
                            store.library.notes[changed].summary=""
                        }
                    }
                if store.loadingNotes {
                    Text(store.noteStatus)
                    Button("Cancel·la"){store.cancel()}.buttonStyle(PocketButton(bright:false))
                } else {
                    Button("Transcriu al dispositiu"){store.audio(item,transcribe:true)}.buttonStyle(PocketButton(bright:false)).disabled(store.busy)
                }
            }
            if !item.transcript.trim.isEmpty {
                SectionPanel("Cerca local","Prova «Busca a les meves notes la factura». La Mica llegirà el títol i un fragment al mòbil o al rellotge. La cerca no envia dades a la IA.") {
                    Toggle("Inclou la nota en les cerques per veu",isOn:Binding(
                        get:{item.lookup==true},set:{store.allowSearch(item.id,enabled:$0)})).tint(Paint.mint)
                }
                SectionPanel("Pregunta a la nota","La transcripció i la pregunta es compartiran amb \(store.library.profile.provider.rawValue).") {
                    if !item.summary.isEmpty {Text(item.summary).textSelection(.enabled)}
                    Button("Resumeix i proposa etiquetes") {
                        store.prepareReview([item],"Resumeix aquesta nota. Afegeix una categoria, tres etiquetes i els acords explícits, si n’hi ha.",summary:true)
                    }.buttonStyle(PocketButton()).disabled(store.busy || store.library.profile.provider == .none)
                    TextField("Pregunta sobre la nota",text:$question,axis:.vertical).entry()
                    Button("Revisa la consulta"){store.prepareReview([item],question)}
                        .buttonStyle(PocketButton(bright:false)).disabled(store.busy || question.trim.isEmpty || store.library.profile.provider == .none)
                }
            }
            Button("Esborra la còpia local",role:.destructive){removal=true}.buttonStyle(PocketButton(color:Paint.warm,bright:false))
                .confirmationDialog("Esborrar la nota d’aquest dispositiu?",isPresented:$removal) {
                    Button("Esborra",role:.destructive){store.remove(item)}
                }
        } else {
            if store.capture==nil {
                SectionPanel("Enregistra una nota","Pots afegir-hi marques i bloquejar la pantalla. L’àudio es queda en aquest dispositiu.") {
                    Button {store.startCapture(.note)} label:{ Label("Grava una nota",systemImage:"waveform") }
                        .buttonStyle(PocketButton(color:Paint.warm)).disabled(store.loadingNotes || store.busy)
                }
            }
            SectionPanel("Importa una nota","Pots obrir un WAV o un Ogg de la Mica. Per baixar notes per Bluetooth, permet l’accés al rellotge durant deu minuts.") {
                Button("Tria un fitxer"){files=true}.buttonStyle(PocketButton())
                if store.watch.connected {
                    Button("Llegeix la llista del rellotge"){store.watch.list()}.buttonStyle(PocketButton(bright:false))
                    Text(store.watch.state).font(.callout).foregroundStyle(Paint.muted)
                    if store.watch.importing != nil {Text("\(store.watch.received/1024) kB")}
                    ForEach(store.watch.notes) {note in
                        Button(note.label){store.watch.download(note)}.buttonStyle(PocketButton(bright:false)).disabled(store.watch.importing != nil)
                    }
                }
            }.fileImporter(isPresented:$files,allowedContentTypes:[.wav,UTType(filenameExtension:"ogg") ?? .audio]) {result in
                do {store.importFile(try result.get())} catch {store.error=error.localizedDescription}
            }
            if !store.library.notes.isEmpty {
                TextField("Cerca notes, etiquetes o paraules",text:$store.search).entry()
                let candidates=store.library.notes.filter{!$0.transcript.trim.isEmpty}
                if candidates.count>=2 {
                    DisclosureGroup("Pregunta a diverses notes") {
                        Text("Selecciona fins a quatre transcripcions.").font(.callout).foregroundStyle(Paint.muted)
                        ForEach(candidates) { note in
                            let on=selectedNotes.contains(note.id)
                            Button {
                                if on {selectedNotes.remove(note.id)} else {selectedNotes.insert(note.id)}
                            } label:{
                                Label(note.reference+" "+note.title,systemImage:on ? "checkmark.circle.fill":"circle")
                                    .foregroundStyle(on ? Paint.mint:Paint.cream).frame(maxWidth:.infinity,alignment:.leading).padding(.vertical,6)
                            }.buttonStyle(.plain).disabled(!on && selectedNotes.count>=4)
                        }
                        TextField("Què vols comparar?",text:$across).entry()
                        Button("Revisa la consulta"){
                            store.prepareReview(candidates.filter{selectedNotes.contains($0.id)},across)
                        }.buttonStyle(PocketButton()).disabled(store.busy || across.trim.isEmpty || selectedNotes.isEmpty)
                    }.padding(17).background(Paint.card,in:RoundedRectangle(cornerRadius:20))
                }
                ForEach(store.visibleNotes) { note in
                    Button {store.selected=note.id} label:{
                        HStack {
                            Image(systemName:"waveform").foregroundStyle(Paint.lavender)
                            VStack(alignment:.leading,spacing:4) {
                                Text(note.title).font(.headline)
                                Text(note.date.formatted(date:.abbreviated,time:.shortened)).font(.caption).foregroundStyle(Paint.muted)
                            }
                            Spacer()
                            Image(systemName:"chevron.right").foregroundStyle(Paint.muted)
                        }.padding(18).background(Paint.card,in:RoundedRectangle(cornerRadius:18))
                    }.buttonStyle(.plain)
                }
            }
        }
    }
}

private struct CalendarPanel:View {
    @ObservedObject var watch:WatchLink
    @ObservedObject var sync:AgendaSync
    @State private var showCalendar=false
    @State private var marked=Set<String>()
    @State private var sendPlace=false
    @State private var lead=0
    @State private var automatic=false
    @State private var target:UUID?
    private func selection(_ id:String)->Binding<Bool> {
        Binding(get:{marked.contains(id)},set:{ active in
            if active {marked.insert(id)} else {marked.remove(id)}
        })
    }
    private func open(){
        marked=sync.chosen;sendPlace=sync.locations;automatic=sync.active;lead=sync.lead
        target=watch.peer;sync.list()
    }
    var body:some View {
        SectionPanel("Calendari i agenda","Dia, setmana, mes i llista. Combina els teus calendaris amb iCal i CalDAV. La Mica conserva fins a 96 cites mentre hi està connectada.") {
            if let calendars=sync.choices {
                if calendars.isEmpty {Text("No hi ha calendaris disponibles.").foregroundStyle(Paint.warm)}
                ForEach(calendars){ cal in
                    Toggle(isOn:selection(cal.id)){
                        VStack(alignment:.leading,spacing:4){
                            Text(cal.title).font(.headline)
                            if !cal.account.isEmpty {Text(cal.account).font(.caption).foregroundStyle(Paint.muted)}
                        }
                    }.toggleStyle(.switch)
                }
                Divider()
                Toggle("Inclou el lloc de cada cita",isOn:$sendPlace).toggleStyle(.switch)
                Toggle("Sincronitza automàticament amb aquesta Mica",isOn:$automatic)
                    .toggleStyle(.switch).disabled(!watch.connected || (marked.isEmpty && !sync.subscribed) || target != watch.peer)
                Text(watch.connected ? "S’actualitza en connectar, quan canvies una cita i en desbloquejar la Mica.":
                    "Connecta el rellotge per activar la sincronització automàtica.").font(.callout).foregroundStyle(Paint.muted)
                Picker("Avís al canell",selection:$lead){
                    Text("Cap avís").tag(0)
                    ForEach(DayAgenda.leads.dropFirst(),id:\.self){minutes in
                        Text("\(minutes) minuts abans").tag(minutes)
                    }
                }
                Text("Avís visual de les cites amb hora mentre la Mica estigui connectada i desbloquejada. Respecta No molestis.")
                    .font(.callout).foregroundStyle(Paint.muted)
                Button("Desa la selecció"){
                    sync.configure(marked,place:sendPlace,automatic:automatic && target==watch.peer,minutes:lead)
                }.buttonStyle(PocketButton()).disabled(target != watch.peer)
                Button("Cancel·la"){sync.cancelEdit()}.buttonStyle(PocketButton(bright:false))
            } else {
                Button("Obre Calendari · iCal i CalDAV"){showCalendar=true}.buttonStyle(PocketButton())
                Button(sync.chosen.isEmpty ? "Tria calendaris":"Tria calendaris · \(sync.chosen.count)"){open()}
                    .buttonStyle(PocketButton(bright:false)).disabled(sync.loading)
                if !sync.allowed {
                    Button("Deixa d’utilitzar els calendaris locals"){
                        sync.configure([],place:sync.locations,automatic:false,minutes:sync.lead)
                    }.buttonStyle(PocketButton(bright:false))
                }
                if !sync.chosen.isEmpty || sync.subscribed {
                    Text(sync.mode).font(.callout).foregroundStyle(sync.active ? Paint.mint:Paint.muted)
                    Button("Sincronitza ara"){sync.refresh(manual:true)}.buttonStyle(PocketButton()).disabled(!watch.connected)
                    Button("Retira l’agenda de la Mica"){sync.retire()}.buttonStyle(.plain).foregroundStyle(Paint.warm)
                }
            }
            if sync.loading {ProgressView().controlSize(.small)}
            if !sync.status.isEmpty {Text(sync.status).font(.callout).foregroundStyle(Paint.muted)}
        }
        .onChange(of:watch.peer){_,_ in sync.cancelEdit()}
        .sheet(isPresented:$showCalendar){CalendarSheet(page:sync.page)}
    }
}

private struct AppointmentEditor:View {
    @ObservedObject var store:Pocket
    @State private var removing=false
    private var title:Binding<String>{Binding(get:{store.library.eventDraft ?? ""},set:{store.library.eventDraft=$0})}
    private var date:Binding<Date>{Binding(get:{store.library.eventDate ?? Date()},set:{store.library.eventDate=$0})}
    private var others:[CalendarDraft]{store.library.otherDrafts ?? []}
    var body:some View {
        SectionPanel("Cita pendent","Revisa el títol, el dia i l’hora. La cita només s’afegeix quan ho confirmis.") {
            if !others.isEmpty {
                Menu("Altres esborranys · \(others.count)") {
                    ForEach(others){draft in
                        Button(draft.title+(draft.date.map{" · "+$0.formatted(date:.abbreviated,time:.shortened)} ?? "")){
                            store.library.chooseDraft(draft)
                        }
                    }
                }
            }
            TextField("Títol de la cita",text:title).entry()
            if let time=store.library.eventDate {
                DatePicker("Quan",selection:date,displayedComponents:[.date,.hourAndMinute])
                Text(TimeZone.current.identifier+"   ·   30 minuts   ·   Avís 10 minuts abans").font(.caption).foregroundStyle(Paint.muted)
                if time<=Date(){Text("Tria una hora futura.").foregroundStyle(Paint.warm)}
                Button("Desa la cita al calendari"){
                    store.addEvent(title.wrappedValue,at:time)
                }.buttonStyle(PocketButton()).disabled(title.wrappedValue.trim.isEmpty || time<=Date())
            } else {
                Button("Tria el dia i l’hora"){
                    store.library.eventDate=Date(timeIntervalSince1970:floor(Date().timeIntervalSince1970/60)*60+3600)
                }.buttonStyle(PocketButton(bright:false))
            }
            if !title.wrappedValue.trim.isEmpty || store.library.eventDate != nil {
                Button("Descarta l’esborrany"){removing=true}.buttonStyle(.plain).foregroundStyle(Paint.warm)
                    .confirmationDialog("Descarta l’esborrany?",isPresented:$removing,titleVisibility:.visible) {
                        Button("Descarta",role:.destructive){store.library.dismissDraft()}
                        Button("Cancel·la",role:.cancel){}
                    }
            }
        }.disabled(store.savingEvent)
    }
}
private struct Today:View {
    @ObservedObject var store:Pocket
    var body:some View {
        if store.library.eventDraft != nil {
            AppointmentEditor(store:store)
        }
        CalendarPanel(watch:store.watch,sync:store.schedule)
        if store.library.eventDraft == nil {
            Button("Prepara una nova cita"){store.library.chooseDraft(nil);store.library.eventDraft=""}
                .buttonStyle(PocketButton(bright:false))
        }
        SectionPanel("Memòria","Escriu aquí el context que vols que l’assistent tingui en compte. El pots modificar o esborrar.") {
            TextEditor(text:$store.library.memory).scrollContentBackground(.hidden).frame(minHeight:78).entry()
            Toggle("Inclou la memòria en les preguntes",isOn:$store.library.shareMemory)
                .toggleStyle(.switch).disabled(store.library.profile.provider == .none)
        }
        SectionPanel("Llista de la compra","Només en aquest dispositiu") {
            TextEditor(text:$store.library.shopping).scrollContentBackground(.hidden).frame(minHeight:85).entry()
        }
        SectionPanel("Recordatoris","Sense alarma. Per rebre un avís, desa una cita al calendari.") {
            TextEditor(text:Binding(get:{store.library.reminders ?? ""},set:{store.library.reminders=$0}))
                .scrollContentBackground(.hidden).frame(minHeight:78).entry()
        }
        SectionPanel("Diari","Només en aquest dispositiu") {
            TextEditor(text:$store.library.diary).scrollContentBackground(.hidden).frame(minHeight:120).entry()
            Button("Afegeix la data d’avui") {store.library.diary+="\n"+Date().formatted(date:.complete,time:.omitted)+"\n"}
                .buttonStyle(PocketButton(bright:false))
        }
    }
}
private struct PhoneAlerts:View {
    @ObservedObject var watch:WatchLink
    @State private var bundle=""
    private var apps:[String] { watch.known.union(watch.alerts.apps).sorted() }
    private func selection(_ id:String)->Binding<Bool> {
        Binding(get:{watch.alerts.apps.contains(id)},set:{ active in
            if !active {watch.alerts.apps.remove(id)}
            else if watch.alerts.apps.count<16 {watch.alerts.apps.insert(id)}
        })
    }
    var body:some View {
        SectionPanel("Notificacions de l’iPhone","En activar-les, la Mica consulta l’identificador de l’app. Només sol·licita el text de les apps triades quan n’actives la previsualització. Les notificacions no passen per la IA.") {
            Toggle("Comparteix amb aquesta Mica",isOn:Binding(
                get:{watch.alerts.allows(watch.peer)},set:{watch.alerts.allow($0 ? watch.peer:nil)}
            )).disabled(watch.peer==nil)
            if watch.alerts.enabled && !watch.alerts.allows(watch.peer) {
                Text("Les notificacions estan reservades al rellotge autoritzat. En activar un altre rellotge, deixaràs de compartir-les amb l’anterior.").foregroundStyle(Paint.muted).font(.callout)
                Button("Retira l’autorització"){watch.alerts.allow(nil)}.buttonStyle(.plain).foregroundStyle(Paint.warm)
            }
            if watch.alerts.allows(watch.peer) {
                Toggle("Mostra el títol i el missatge",isOn:$watch.alerts.preview)
                Toggle("Permet rebutjar trucades",isOn:$watch.alerts.calls)
                Text("Aplicacions permeses · \(watch.alerts.apps.count)/16").font(.headline)
                ForEach(apps,id:\.self) { app in
                    Toggle(isOn:selection(app)) {
                        Text(["com.apple.MobileSMS":"Missatges","com.apple.mobilephone":"Telèfon","com.apple.mobilemail":"Mail"][app] ?? app).font(.callout)
                    }.disabled(!watch.alerts.apps.contains(app) && watch.alerts.apps.count>=16)
                }
                Text("Les altres apps apareixeran en rebre la primera notificació. També pots afegir-ne l’identificador ara.").font(.caption).foregroundStyle(Paint.muted)
                TextField("com.exemple.app",text:$bundle).entry().autocorrectionDisabled()
                Button("Afegeix l’aplicació"){watch.alerts.apps.insert(bundle);bundle=""}
                    .buttonStyle(PocketButton(bright:false)).disabled(!AlertChoices.valid(bundle) || watch.alerts.apps.count>=16)
                Button("Torna a connectar les notificacions"){watch.updateAlerts()}.buttonStyle(.plain).foregroundStyle(Paint.mint)
            }
            if !watch.alertStatus.isEmpty {Text(watch.alertStatus).font(.callout).foregroundStyle(Paint.muted)}
        }.toggleStyle(.switch).onChange(of:watch.alerts) { _,_ in watch.updateAlerts() }
    }
}
private struct PairPanel:View {
    @ObservedObject var store:Pocket
    @State private var browse=false
    @State private var invitation:PocketRelay.Invitation?
    private func read(_ result:Result<URL,Error>){
        guard let path=try? result.get() else{return}
        Task {
            do {
                invitation=try await Task.detached(priority:.userInitiated){
                    let permitted=path.startAccessingSecurityScopedResource()
                    defer {if permitted{path.stopAccessingSecurityScopedResource()}}
                    let file=try FileHandle(forReadingFrom:path)
                    defer{try? file.close()}
                    return try PocketRelay.Invitation(file.read(upToCount:4097) ?? Data())
                }.value
            }catch{store.error=(error as? RelayFailure)?.message ?? "Tria una invitació mica-pocket.json vàlida."}
        }
    }
    var body:some View {
        Button("Vincula el pont"){browse=true}.buttonStyle(PocketButton()).disabled(store.busy)
            .fileImporter(isPresented:$browse,allowedContentTypes:[.json],onCompletion:read)
            .alert(item:$invitation){ link in
                let scope=link.relay.engine=="talk" ?
                    "Cada pregunta de veu es transmetrà a OpenClaw Realtime i al seu proveïdor. Pot utilitzar les eines de la sessió." :
                    link.relay.engine=="agent" ?
                    "Compartiràs amb el rellotge una sessió d’OpenClaw, el seu historial i les eines autoritzades." :
                    "El pont processarà el text amb el motor indicat."
                return Alert(title:Text("Vincula Mica Pont"),message:Text(link.relay.label+"\n\nPetjada del pont\n"+link.relay.code +
                    "\n\nCompara-la amb la que mostra el pont. Accepta només si coincideix i has creat tu la invitació.\n\n"+scope +
                    " Se substituirà l’assistent actual i es desactivaran la memòria compartida i la veu del canell."),
                    primaryButton:.default(Text("Coincideix · Vincula")){store.enroll(link)},secondaryButton:.cancel(Text("Cancel·la")))
            }
        if store.pending.provider == .relay,let target=store.pending.relay {
            Text(target.label+"\nPetjada · "+target.code).font(.callout).foregroundStyle(Paint.mint)
            if target.engine=="talk" {
                Text("Prem la mascota per parlar. En deixar-la anar, l’àudio de la pregunta s’enviarà al proveïdor de Realtime configurat a OpenClaw. Les notes llargues no s’hi envien.").font(.callout).foregroundStyle(Paint.muted)
            } else {
              Toggle("Envia la veu del canell a Whisper del meu pont",isOn:Binding(
                get:{store.pending.relaySpeech==true},set:{store.pending.relaySpeech=$0}
            )).toggleStyle(.switch)
            Text("Si ho actives, cada pregunta del canell enviarà fins a 15 segons d’àudio al teu ordinador. Les gravacions llargues es queden aquí. Desa els ajustos per aplicar el canvi.").font(.callout).foregroundStyle(Paint.muted)
            }
            Button("Desvincula aquest pont") {
                store.pending.provider = .none;store.pending.wrist=false;store.pending.voicePeer=nil
                store.configure()
            }.buttonStyle(.plain).foregroundStyle(Paint.warm)
            Text("Per revocar l’accés d’un altre dispositiu, obre Mica Pont a l’ordinador.").font(.caption).foregroundStyle(Paint.muted)
        } else {
            Text("Crea una invitació de deu minuts a Mica Pont per utilitzar OpenClaw, Ollama o Apple Intelligence al teu ordinador. Importa aquí mica-pocket.json.").font(.callout).foregroundStyle(Paint.muted)
        }
    }
}
private struct SettingsPane:View {
    @ObservedObject var store:Pocket
    var body:some View {
        SectionPanel("Qui respon?","Si tries un servei en xarxa, rebrà les preguntes, el context activat i fins a vuit missatges recents. L’agent d’OpenClaw té l’historial de la seva sessió.") {
            PairPanel(store:store)
            Picker("Assistent",selection:$store.pending.provider) {
                ForEach(Provider.allCases) {p in Text(p.rawValue).tag(p)}
            }.pickerStyle(.menu).onChange(of:store.pending.provider) { _,next in
                store.draftKey=""
                store.pending.model=next == .relay ? store.pending.relay?.target ?? "" : next == .claw ? "openclaw:main":""
                store.pending.url=""
            }
            if store.pending.provider.network && store.pending.provider != .relay {
                if store.pending.provider.custom {
                    TextField("https://…/v1/chat/completions",text:$store.pending.url).entry().autocorrectionDisabled()
                } else {Text(store.pending.address).font(.caption).foregroundStyle(Paint.muted).textSelection(.enabled)}
                TextField("Identificador del model",text:$store.pending.model).entry().autocorrectionDisabled()
                SecureField("Clau del servei",text:$store.draftKey).entry()
                Text("La clau queda al clauer. Si canvies de servei, el context anterior es conserva només a la biblioteca local i la memòria compartida es desactiva.").font(.caption).foregroundStyle(Paint.muted)
                if store.pending.provider == .claw {
                    Text("Connecta un accés HTTPS restringit a l’assistent. Evita credencials d’administració.").font(.callout).foregroundStyle(Paint.warm)
                }
                if store.pending.identity==store.library.profile.identity {
                    Button("Elimina la clau"){store.configure(remove:true)}.buttonStyle(.plain).foregroundStyle(Paint.warm)
                }
            } else if store.pending.provider == .apple {
                Text("Requereix Apple Intelligence activada i un idioma compatible amb el model local.").foregroundStyle(Paint.muted)
            }
        }
        SectionPanel("Veu i notes") {
            Picker("Idioma del xat i les notes",selection:$store.pending.language) {
                Text("Català").tag("ca");Text("Castellano").tag("es");Text("English").tag("en");Text("Italiano").tag("it")
            }.pickerStyle(.menu)
            Toggle(store.pending.realtime ? "Autoritza la veu d’aquesta Mica a Realtime":"Envia el dictat d’aquesta Mica a l’assistent",isOn:Binding(
                get:{store.pending.voiceAllowed(store.watch.peer)},set:{on in
                    store.pending.wrist=on;store.pending.voicePeer=on ? store.watch.peer:nil
                }
            )).toggleStyle(.switch).disabled(store.watch.peer==nil)
            if store.pending.wrist==true && !store.pending.voiceAllowed(store.watch.peer) {
                Text("La veu només s’activa per a la Mica autoritzada.").font(.callout).foregroundStyle(Paint.muted)
                Button("Retira l’autorització de veu"){
                    store.pending.wrist=false;store.pending.voicePeer=nil
                }.buttonStyle(.plain).foregroundStyle(Paint.warm)
            } else if store.watch.peer==nil {
                Text("Connecta la Mica per autoritzar-ne el dictat.").font(.callout).foregroundStyle(Paint.muted)
            }
            Picker("Resposta",selection:$store.pending.speech){
                Text("Només text").tag(false);Text("Veu i text").tag(true)
            }.pickerStyle(.segmented)
            Text("Si tries Text al rellotge, la resposta sempre serà silenciosa. Per sentir-la, tria Veu també al rellotge.").foregroundStyle(Paint.muted).font(.callout)
        }
        Button("Desa els ajustos"){store.configure()}.buttonStyle(PocketButton())
        #if os(iOS)
        PhoneAlerts(watch:store.watch)
        #endif
        Text("Mica Pocket · 0.9.0-rc15").font(.caption).foregroundStyle(Paint.muted)
    }
}
