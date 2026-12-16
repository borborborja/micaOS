import SwiftUI
import UniformTypeIdentifiers

struct PocketView:View {
    @ObservedObject var store:Pocket
    @Environment(\.scenePhase) private var phase
    private var header:some View {
        HStack {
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
                case 0:Home(store:store)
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
            if area.size.width>=730 {
                HStack(spacing:0) {
                    VStack(alignment:.leading,spacing:26) {
                        HStack(spacing:6) {
                            Seed().frame(width:44,height:44)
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
        .onChange(of:phase) { _,value in if value == .background {store.background()} else if value != .active {store.save()} }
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
    var body:some View {
        let w=store.watch
        VStack(spacing:11) {
            ZStack {
                Circle().stroke(Paint.mint.opacity(0.13),lineWidth:1).frame(width:189,height:189)
                Circle().stroke(Paint.mint.opacity(0.18),lineWidth:1).frame(width:156,height:156)
                Seed(talking:w.listening || store.speaking,pixel:w.appearance?.pixel ?? true,tint:w.appearance?.ink ?? Paint.mint).frame(width:150,height:150)
                Circle().fill(Paint.warm).frame(width:7,height:7).offset(x:73,y:-60)
            }
            Text(w.connected ? "Hola, "+(w.appearance?.name ?? "Mica") : "Connecta la Mica").font(.system(size:25,weight:.medium,design:.rounded))
            Text(w.state).font(.callout).foregroundStyle(Paint.muted).multilineTextAlignment(.center)
            if w.connecting || w.scanning {ProgressView().controlSize(.small)}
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

extension Appearance {
    var ink:Color {
        [Paint.mint,Paint.warm,Color(red:0.68,green:0.78,blue:1),Color(red:1,green:0.60,blue:0.68),Paint.lavender][color]
    }
}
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
            Text(store.library.profile.provider.rawValue).foregroundStyle(Paint.mint)
            Spacer()
            if !store.library.turns.isEmpty {Button("Esborra el xat"){clear=true}.buttonStyle(.plain).foregroundStyle(Paint.muted)}
        }.confirmationDialog("Esborrar tot el xat?",isPresented:$clear) {
            Button("Esborra",role:.destructive){store.cancel();store.library.turns=[];store.library.contextStart=0;store.localResult=""}
        }
        if !store.localResult.isEmpty {Text(store.localResult).foregroundStyle(Paint.mint).textSelection(.enabled)}
        if store.library.turns.isEmpty {
            SectionPanel("Què vols saber?",store.library.profile.provider == .none ?
                      "Pots dir «Afegeix llet a la llista de la compra» o «Recorda’m trucar» en local. Tria l’assistent a Ajustos per fer altres consultes." :
                      "Pots parlar des del rellotge o escriure aquí. La memòria es controla des d’El meu dia.") {
                Button("Configura l’assistent"){store.tab=4}.buttonStyle(PocketButton(bright:false))
            }
        }
        ForEach(Array(store.library.turns.enumerated()),id:\.element.id) { index,item in
            if index>0 && index==store.library.contextStart {
                Text("Conversa nova · el context anterior queda en aquest dispositiu").font(.caption).foregroundStyle(Paint.muted)
            }
            let user=item.role=="user"
            Text(item.content).textSelection(.enabled).padding(16)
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
        HStack {
            TextField("Pregunta a la Mica",text:$store.message,axis:.vertical).lineLimit(1...7).entry().onSubmit { ask() }
            Button {if store.busy {store.cancel()} else {ask()} } label:{
                Image(systemName:store.busy ? "stop.fill":"arrow.up").font(.title2.bold())
                    .frame(width:46,height:46).background(Paint.mint,in:Circle()).foregroundStyle(Paint.base)
            }.buttonStyle(.plain).accessibilityLabel(store.busy ? "Atura":"Envia")
        }
        if store.playingReply {
            Button("Atura la veu"){store.stopPlayback()}.buttonStyle(PocketButton(bright:false))
        } else if store.capture==nil && !store.busy {
            Button {store.startCapture(.question)} label:{Label("Parla amb la Mica",systemImage:"mic.fill")}
                .buttonStyle(PocketButton(bright:false))
            Text("Toca Envia quan acabis. La transcripció es fa aquí. Només s’envia el text a l’assistent triat.")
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
                        if let changed=store.library.notes.firstIndex(where:{$0.id==item.id}),!store.library.notes[changed].summary.isEmpty {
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

private struct Today:View {
    @ObservedObject var store:Pocket
    @State private var date=Date().addingTimeInterval(3600)
    private var event:Binding<String> {Binding(get:{store.library.eventDraft ?? ""},set:{store.library.eventDraft=$0})}
    var body:some View {
        SectionPanel("Agenda","Envia fins a deu actes pendents d’avui, amb l’hora, el títol i el lloc. La Mica els manté en memòria fins que es desconnecta.") {
            Button("Envia al rellotge"){store.syncAgenda()}.buttonStyle(PocketButton()).disabled(!store.watch.connected)
            TextField("Nova cita",text:event).entry()
            DatePicker("Quan",selection:$date)
            Button("Desa la cita al calendari"){
                store.addEvent(event.wrappedValue,at:date)
            }.buttonStyle(PocketButton(bright:false)).disabled(event.wrappedValue.trim.isEmpty)
            Text("Durada de 30 minuts i avís 10 minuts abans.").font(.caption).foregroundStyle(Paint.muted)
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
        SectionPanel("Avisos de l’iPhone","En activar-los, la Mica consulta l’identificador de l’app. Només sol·licita el text de les apps triades quan n’actives la previsualització. Els avisos no passen per la IA.") {
            Toggle("Comparteix els avisos",isOn:$watch.alerts.enabled)
            if watch.alerts.enabled {
                Toggle("Mostra el títol i el missatge",isOn:$watch.alerts.preview)
                Toggle("Permet rebutjar trucades",isOn:$watch.alerts.calls)
                Text("Aplicacions permeses · \(watch.alerts.apps.count)/16").font(.headline)
                ForEach(apps,id:\.self) { app in
                    Toggle(isOn:selection(app)) {
                        Text(["com.apple.MobileSMS":"Missatges","com.apple.mobilephone":"Telèfon","com.apple.mobilemail":"Mail"][app] ?? app).font(.callout)
                    }.disabled(!watch.alerts.apps.contains(app) && watch.alerts.apps.count>=16)
                }
                Text("Les altres apps apareixeran en rebre el primer avís. També pots afegir-ne l’identificador ara.").font(.caption).foregroundStyle(Paint.muted)
                TextField("com.exemple.app",text:$bundle).entry().autocorrectionDisabled()
                Button("Afegeix l’aplicació"){watch.alerts.apps.insert(bundle);bundle=""}
                    .buttonStyle(PocketButton(bright:false)).disabled(!AlertChoices.valid(bundle) || watch.alerts.apps.count>=16)
                Button("Torna a connectar els avisos"){watch.updateAlerts()}.buttonStyle(.plain).foregroundStyle(Paint.mint)
            }
            if !watch.alertStatus.isEmpty {Text(watch.alertStatus).font(.callout).foregroundStyle(Paint.muted)}
        }.toggleStyle(.switch).onChange(of:watch.alerts) { _,_ in watch.updateAlerts() }
    }
}
private struct SettingsPane:View {
    @ObservedObject var store:Pocket
    var body:some View {
        SectionPanel("Qui respon?","El dictat de veu és local. Si tries un servei en xarxa, rebrà les preguntes, el context activat i fins a vuit missatges recents d’aquesta conversa.") {
            Picker("Assistent",selection:$store.pending.provider) {
                ForEach(Provider.allCases) {p in Text(p.rawValue).tag(p)}
            }.pickerStyle(.menu).onChange(of:store.pending.provider) { _,next in
                store.draftKey=""
                store.pending.model=next == .claw ? "openclaw:main":""
                store.pending.url=""
            }
            if store.pending.provider.network {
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
            Toggle("Envia el dictat del canell a l’assistent",isOn:Binding(
                get:{store.pending.wrist==true},set:{store.pending.wrist=$0}
            )).toggleStyle(.switch)
            Toggle("Envia veu al rellotge",isOn:$store.pending.speech).toggleStyle(.switch)
            Text("En parlar des del rellotge, s’utilitza el seu idioma. Si el dispositiu no té dictat local per a aquest idioma, la Mica ho indica a la pantalla.").foregroundStyle(Paint.muted).font(.callout)
        }
        Button("Desa els ajustos"){store.configure()}.buttonStyle(PocketButton())
        #if os(iOS)
        PhoneAlerts(watch:store.watch)
        #endif
        Text("Mica Pocket · 0.9.0-rc1").font(.caption).foregroundStyle(Paint.muted)
    }
}
