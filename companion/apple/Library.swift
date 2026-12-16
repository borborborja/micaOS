import Combine
import EventKit
import AVFoundation
import Foundation

struct Note:Identifiable,Codable,Equatable {
    let id:UUID
    var title:String
    var date:Date
    let file:String
    var marks:String
    var transcript="",summary="",tags=""
    var lookup:Bool?
    var reference:String { "["+String(id.uuidString.prefix(7))+"]" }
}
struct CalendarDraft:Codable,Identifiable,Equatable {
    let id:UUID
    var title:String
    var date:Date?
}
struct Library:Codable {
    var notes:[Note]=[]
    var profile=Profile()
    var turns:[Turn]=[]
    var contextStart=0
    var memory="",shopping="",diary=""
    var reminders:String?, eventDraft:String?
    var eventDate:Date?
    var otherDrafts:[CalendarDraft]?
    mutating func chooseDraft(_ proposal:CalendarDraft?){
        var items=otherDrafts ?? []
        if let proposal {items.removeAll{$0.id==proposal.id}}
        if let old=eventDraft, !old.trim.isEmpty {items.insert(CalendarDraft(id:UUID(),title:old,date:eventDate),at:0)}
        otherDrafts=items
        eventDraft=proposal?.title;eventDate=proposal?.date
    }
    mutating func dismissDraft(){
        eventDraft=nil;eventDate=nil
        if let next=otherDrafts?.first {chooseDraft(next)}
    }
    var shareMemory=false
    var name="Mica"
    var style:String?
}
@MainActor final class Pocket:NSObject,ObservableObject,@preconcurrency AVAudioPlayerDelegate,@preconcurrency AVAudioRecorderDelegate {
    let watch=WatchLink()
    private let input=LocalSpeech(), speaker=VoiceOutput()
    private var live:LiveInput?
    private var watchInput=false
    private var player:AVAudioPlayer?
    private var recorder:AVAudioRecorder?
    private var questionProfile:String?
    private var meters:Task<Void,Never>?
    private var starting:UUID?
    enum Capture {case note,question}
    @Published private(set) var capture:Capture?
    @Published private(set) var elapsed=0
    @Published private(set) var bookmarks:[Int]=[]
    @Published private(set) var playingReply=false
    let schedule:AgendaSync
    private var cancellable:AnyCancellable?
    private var work:Task<Void,Never>?
    private var reading:Task<Void,Never>?
    private var persist:Task<Void,Never>?
    private var token=UUID()
    private var resolve:CheckedContinuation<String,Never>?
    private var approvalTimeout:Task<Void,Never>?
    private var requested:LocalAction?
    @Published var review:NoteReview?
    @Published var prompt:LocalAction?
    private var loaded=false
    let root:URL
    @Published var library=Library() {didSet { if loaded { scheduleSave() } }}
    @Published var busy=false
    @Published var speaking=false
    @Published var loadingNotes=false
    @Published private(set) var savingEvent=false
    @Published var status=""
    @Published var noteStatus=""
    @Published var message=""
    @Published var showStage=false
    @Published var localResult=""
    private var found:UUID?
    @Published var playing:UUID?
    @Published var selected:UUID?
    @Published var tab=0
    @Published var pending=Profile()
    @Published var draftKey=""
    @Published var search=""
    @Published var error=""
    private var profile:Profile {library.profile}
    var character:Appearance {watch.appearance ?? library.style.flatMap(Appearance.parse) ?? Appearance()}
    var visibleNotes:[Note] {
        let q=search.trim
        return library.notes.filter { q.isEmpty || [$0.title,$0.transcript,$0.summary,$0.tags].contains { $0.localizedCaseInsensitiveContains(q) } }
    }
    init(directory:URL?=nil) {
        schedule=AgendaSync(watch)
        root=directory ?? FileManager.default.urls(for:.applicationSupportDirectory,in:.userDomainMask)[0].appendingPathComponent("cat.micaos.pocket",isDirectory:true)
        super.init()
        do {
            try FileManager.default.createDirectory(at:root,withIntermediateDirectories:true,attributes:[.posixPermissions:0o700])
            var privateFolder=root
            var attributes=URLResourceValues()
            attributes.isExcludedFromBackup=true
            try? privateFolder.setResourceValues(attributes)
            let data=root.appendingPathComponent("library.json")
            if FileManager.default.fileExists(atPath:data.path) {
                library=try JSONDecoder().decode(Library.self,from:Data(contentsOf:data))
                guard library.notes.allSatisfy({ $0.file==$0.id.uuidString+".wav" || $0.file==$0.id.uuidString+".ogg" })
                else { library.notes=[];throw PocketError("El catàleg no és vàlid.") }
                pending=library.profile
            }
            loaded=true
            recoverCaptures()
            for file in try FileManager.default.contentsOfDirectory(at:root,includingPropertiesForKeys:nil)
                where file.pathExtension=="part" || file.lastPathComponent.hasPrefix("preview-") { try? FileManager.default.removeItem(at:file) }
        } catch { self.error="No s’ha pogut obrir la biblioteca. "+error.localizedDescription }
        watch.schedule=schedule
        if directory==nil{watch.wake.activate()}
        watch.directory=root
        watch.decision={ [weak self] value in self?.decide(value,fromWatch:true) }
        cancellable=watch.objectWillChange.sink { [weak self] _ in self?.objectWillChange.send() }
        watch.startInput={ [weak self] language in
            guard let self,self.capture==nil,self.profile.voiceAllowed(self.watch.peer) else {return}
            self.cancel(send:false)
            self.watchInput=true
            guard !self.profile.relayDictation && !self.profile.realtime else{return}
            self.live=LiveInput(language) { [weak self] text in self?.watch.preview(text) }
        }
        watch.incoming={ [weak self] block in self?.live?.push(block) }
        watch.voice={ [weak self] audio,language in
            guard let self else {return}
            guard self.watchInput,self.profile.voiceAllowed(self.watch.peer) else {
                let reason = !self.profile.voiceAllowed(self.watch.peer) ? "Activa la veu a l’app" : self.capture==nil ? "Torn cancel·lat" : "Gravació en curs"
                self.watch.enqueue("A"+reason);self.watch.enqueue("D")
                self.status=reason
                return
            }
            let stream=self.live
            self.live=nil;self.watchInput=false
            self.answer(nil,pcm:audio,language:language,stream:stream)
        }
        watch.stop={ [weak self] in
            guard let self else {return}
            if self.speaking || self.watchInput {self.cancel(send:false)}
        }
        watch.acceptedNote={ [weak self] item,stream,stamp in
            guard let self, self.loaded else { throw PocketError("Biblioteca no disponible.") }
            let id=UUID(),file=id.uuidString+"."+stream.ext,url=self.root.appendingPathComponent(file)
            try stream.finish(stamp,destination:url)
            let note=Note(id:id,title:"R\(item.id) · "+RemoteNote.kinds[item.kind],date:item.date ?? Date(),file:file,
                          marks:String(decoding:stream.markers,as:UTF8.self))
            self.insert(note)
        }
    }
    @discardableResult func save() -> Bool {
        guard loaded else {return false}
        persist?.cancel();persist=nil
        do {
            let url=root.appendingPathComponent("library.json")
            let data=try JSONEncoder().encode(library)
            #if os(iOS)
            try data.write(to:url,options:[.atomic,.completeFileProtection])
            #else
            try data.write(to:url,options:.atomic)
            #endif
            try FileManager.default.setAttributes([.posixPermissions:0o600],ofItemAtPath:url.path)
            return true
        } catch { self.error="No s’han pogut desar els canvis.";return false }
    }
    private func scheduleSave() {
        persist?.cancel()
        persist=Task { [weak self] in
            try? await Task.sleep(nanoseconds:350_000_000)
            if !Task.isCancelled { self?.save() }
        }
    }
    func enroll(_ invitation:PocketRelay.Invitation) {
        guard loaded,capture==nil else{error="Obre la biblioteca i atura la gravació.";return}
        cancel()
        busy=true
        status="Vinculant el pont…"
        let turn=token
        work=Task{ [weak self] in
            guard let self else{return}
            defer{if turn==token{busy=false}}
            do{
                let key=try await invitation.redeem()
                try Task.checkCancellation()
                guard turn==token else{return}
                var next=profile
                next.provider = .relay
                next.relay=invitation.relay;next.relaySpeech=false
                next.url="";next.model=invitation.relay.target
                next.wrist=false;next.voicePeer=nil
                try next.validate()
                try Secret.store(key,next.identity)
                if profile.provider.network && profile.identity != next.identity{
                    try Secret.store("",profile.identity)
                }
                library.contextStart=library.turns.count;library.shareMemory=false
                library.profile=next;pending=next;draftKey=""
                guard save() else{return}
                status="Pont vinculat. Ja pots esborrar la invitació."
            }catch{
                if turn==token && !Task.isCancelled {
                    self.error=error.localizedDescription;status="Comprova la invitació i la xarxa."
                }
            }
        }
    }
    func configure(remove:Bool=false) {
        do {
            try pending.validate()
            guard loaded else {throw PocketError("No s’ha obert la biblioteca.")}
            if pending.provider != .relay {pending.relay=nil;pending.relaySpeech=false}
            if pending.provider.network && pending.provider != .relay && (remove || !draftKey.isEmpty) {
                try Secret.store(remove ? "" : draftKey.trim,pending.identity)
            }
            if profile.wrist != pending.wrist || profile.voicePeer != pending.voicePeer || profile.relayDictation != pending.relayDictation || profile.speech != pending.speech || remove {cancel()}
            if profile.identity != pending.identity {
                cancel()
                if profile.provider.network { try Secret.store("",profile.identity) }
                library.contextStart=library.turns.count
                library.shareMemory=false
            }
            library.profile=pending
            draftKey=""
            save()
            status=remove ? "Clau suprimida." : "Ajustos desats."
        } catch { self.error=error.localizedDescription }
    }
    func addEvent(_ title:String,at date:Date) {
        guard !title.trim.isEmpty,!savingEvent,date > Date() else {return}
        savingEvent=true
        Task {
            defer { savingEvent=false }
            let store=EKEventStore()
            do {
                guard try await store.requestWriteOnlyAccessToEvents(),let dest=store.defaultCalendarForNewEvents
                else { throw PocketError("Permet escriure al calendari als ajustos del sistema.") }
                let event=EKEvent(eventStore:store)
                event.title=title.trim;event.calendar=dest
                event.startDate=date;event.endDate=date.addingTimeInterval(1800)
                event.addAlarm(EKAlarm(relativeOffset:-600))
                try store.save(event,span:.thisEvent,commit:true)
                if library.eventDraft==title && library.eventDate==date {library.dismissDraft();save()}
                if schedule.active {schedule.refresh()}
                status="Cita desada al calendari."
            } catch { self.error=error.localizedDescription }
        }
    }
    func decide(_ value:String,fromWatch:Bool) {
        guard let action=requested,fromWatch==speaking,value==action.id+"+" || value==action.id+"-" || value==action.id+"!" else {return}
        finishApproval(String(value.suffix(1)))
    }
    private func finishApproval(_ accept:String) {
        approvalTimeout?.cancel();approvalTimeout=nil
        let done=resolve
        resolve=nil;prompt=nil;requested=nil
        done?.resume(returning:accept)
    }
    private func confirm(_ action:LocalAction) async -> String {
        guard !Task.isCancelled else {return "-"}
        return await withCheckedContinuation { wait in
            requested=action;resolve=wait
            if speaking {
                watch.enqueue(action.wire)
                status="Confirma l’acció al rellotge."
            } else {
                prompt=action;status="Confirma l’acció."
            }
            approvalTimeout=Task { [weak self] in
                try? await Task.sleep(nanoseconds:48_000_000_000)
                if !Task.isCancelled && self?.requested?.id==action.id {self?.finishApproval("-")}
            }
        }
    }
    func allowSearch(_ id:UUID,enabled:Bool) {
        guard let i=library.notes.firstIndex(where:{$0.id==id}) else {return}
        if !enabled && found==id {cancel();localResult="";found=nil}
        library.notes[i].lookup=enabled && !library.notes[i].transcript.trim.isEmpty
        if !save() {library.notes[i].lookup=false}
    }
    private func local(_ action:LocalAction,_ lang:String) async throws -> String {
        func say(_ code:String)->String {LocalAction.say(code,lang)}
        if action.fact {
            if speaking {
                let value=await watch.readFact(action)
                try Task.checkCancellation()
                return value ?? say("g")
            }
            guard action.kind=="h" || action.kind=="d" else {return say("z")}
            let format=DateFormatter()
            format.locale=Locale(identifier:lang)
            format.dateFormat=action.kind=="h" ? "HH:mm":"EEEE, d MMMM yyyy"
            return format.string(from:Date())
        }
        if !action.writes {
            let text:String
            switch action.kind {
            case "q":
                let candidates=library.notes.filter{$0.lookup==true}
                let lookup=Task.detached(priority:.userInitiated) {
                    try NoteReview.localSearch(candidates,query:action.value)
                }
                let match=try await withTaskCancellationHandler(operation:{try await lookup.value},onCancel:{lookup.cancel()})
                try Task.checkCancellation()
                guard let (note,excerpt)=match,library.notes.contains(note) else {return say("q")}
                found=note.id
                return (note.title.trim.isEmpty ? note.reference:String(note.title.trim.prefix(100)))+". "+excerpt
            case "s":text=library.shopping
            case "r":text=library.reminders ?? ""
            case "a","j","o":
                text=schedule.voice(lang,kind:action.kind)
            default:return say(action.kind)
            }
            return text.trim.isEmpty ? say("n") : String(text.prefix(900))
        }
        if action.kind=="T" && !speaking {return say("w")}
        let onWrist=["B","A","K","C"].contains(action.kind)
        if onWrist && !speaking {return say("u")}
        guard loaded || action.kind=="T" || onWrist else {return say("!")}
        let outcome=await confirm(action)
        guard outcome=="+" else {return say(outcome=="!" && onWrist ? "f":outcome)}
        try Task.checkCancellation()
        func adding(_ line:String,to list:String) -> String {list.trim.isEmpty ? line : list.trim+"\n"+line}
        let before=library
        switch action.kind {
        case "S": library.shopping=adding(action.value,to:library.shopping)
        case "R": library.reminders=adding(action.value,to:library.reminders ?? "")
        case "M":
            library.shareMemory=false
            library.memory=adding(action.value,to:library.memory)
        case "D":
            let now=Date().formatted(date:.abbreviated,time:.shortened)
            library.diary=adding(now+" · "+action.value,to:library.diary)
        case "T","B","A","K","C":return say(action.kind)
        case "E":
            guard !savingEvent,(library.otherDrafts?.count ?? 0)<31 else {return say("!")}
            library.chooseDraft(CalendarDraft(id:UUID(),title:action.eventTitle,date:action.eventDate));tab=3
        default:return say("!")
        }
        guard library.memory.count<=8000,library.shopping.count<=16000,
              (library.reminders?.count ?? 0)<=16000,library.diary.count<=200000,save()
        else {library=before;return say("!")}
        return say(action.kind)
    }
    func cancel(send:Bool=true) {
        live?.cancel();live=nil;watchInput=false
        token=UUID()
        work?.cancel();work=nil
        watch.cancelReading()
        finishApproval("-")
        reading?.cancel();reading=nil
        speaker.stop();input.cancel()
        if playingReply {stopPlayback()}
        if send && speaking { watch.enqueue("D") }
        busy=false;speaking=false;loadingNotes=false;status=""
    }
    func answer(_ text:String?,pcm:[Int16]?=nil,language:String?=nil,here:Bool=false,stream:LiveInput?=nil) {
        guard capture==nil else {
            if pcm != nil && !here { watch.enqueue("AGravació en curs");watch.enqueue("D") }
            return
        }
        guard let question=text?.trim.isEmpty==false ? text : pcm==nil ? nil : "" else {return}
        cancel()
        stopPlayback()
        localResult="";found=nil
        let id=token, locale=language ?? profile.language
        let config=profile
        let read=config.speech && (here || !watch.watchSilent)
        busy=true;speaking=pcm != nil && !here
        status=pcm != nil ? "Transcrivint al dispositiu…" : "Pensant…"
        work=Task { [weak self] in
            guard let self else {return}
            defer {
                if token==id {
                    if speaking {watch.enqueue("D")}
                    busy=false;speaking=false
                }
            }
            do {
                var query=question
                var realtime:PocketRelay.Reply?
                if let pcm {
                    if config.realtime,let relay=config.relay {
                        status="OpenClaw Realtime · Esperant resposta…"
                        if speaking {watch.enqueue("AOpenClaw Realtime…")}
                        let samples=pcm.map{$0.littleEndian}.withUnsafeBytes{Data($0)}
                        let result=try await relay.talk(samples,lang:locale,token:Secret.fetch(config.identity),spoken:read)
                        try Task.checkCancellation()
                        guard token==id,here || (watch.connected && profile.voiceAllowed(watch.peer)) else{return}
                        realtime=result
                        query=result.question.isEmpty ? "Pregunta de veu":result.question
                    }else if !here,config.relayDictation,let relay=config.relay{
                        status="Whisper · Transcrivint al teu pont…"
                        watch.enqueue("ADictant al pont…")
                        let samples=pcm.map{$0.littleEndian}.withUnsafeBytes{Data($0)}
                        query=try await relay.dictate(samples,lang:locale,token:Secret.fetch(config.identity))
                    }else if let final=await stream?.finish() {query=final}
                    else {
                        try Task.checkCancellation()
                        query=try await input.recognize(Sound.pcm(pcm),language:locale)
                    }
                }
                try Task.checkCancellation()
                let history=Array(library.turns.dropFirst(max(0,library.contextStart)))
                let memory=library.shareMemory ? library.memory : ""
                // The gateway already processed this turn. Never reinterpret
                // its transcript as a second local action or model request.
                let action=realtime==nil ? LocalAction.parse(query)?.dated(locale) : nil
                if action==nil {library.turns.append(Turn(role:"user",content:query))}
                message=""
                if speaking {watch.enqueue("A"+query)}
                let reply:String
                if let realtime {
                    reply=realtime.answer.isEmpty ? "Resposta de veu":realtime.answer
                } else if let action {
                    reply=try await local(action,locale)
                } else {
                    guard config.provider != .none else {
                        status="Transcripció local. Tria un assistent a Ajustos per rebre respostes."
                        return
                    }
                    status="Pensant…"
                    reply=try await Assistant.ask(query,profile:config,history:history,memory:memory,language:locale,voice:pcm != nil)
                }
                try Task.checkCancellation()
                guard token==id else {return}
                if let action {
                    // Retain a receipt, never the contents of a private list, in chat.
                    library.turns.append(Turn(role:"assistant",content:action.writes ? reply : "Consulta local",localOnly:true,sources:found.map{[$0]}))
                    if !action.writes {localResult=reply}
                } else {library.turns.append(Turn(role:"assistant",content:reply))}
                if library.turns.count>120 {
                    let amount=library.turns.count-120
                    library.contextStart=max(0,library.contextStart-amount)
                    library.turns.removeFirst(amount)
                }
                let spoken = action==nil ? Readable.plain(reply):reply
                if speaking {
                    watch.reply(spoken)
                    if read {
                        status="Enviant la veu…"
                        let audio:[Int16]
                        if let realtime {audio=realtime.sound}
                        else {audio=try await speaker.make(spoken,language:locale)}
                        try Task.checkCancellation()
                        if !audio.isEmpty {try await watch.sendAudio(audio,text:spoken)}
                    }
                } else if here && read && realtime?.audio.isEmpty != true {
                    status="Preparant la veu…"
                    let samples:[Int16]
                    if let realtime {samples=realtime.sound}
                    else {samples=try await speaker.make(spoken,language:locale)}
                    try Task.checkCancellation()
                    let output=try AVAudioPlayer(data:Sound.localAudio(samples))
                    player=output;output.delegate=self
                    guard output.play() else {throw PocketError("No s’ha pogut reproduir la veu.")}
                    playingReply=true
                }
                status=realtime?.clipped==true ? "Àudio limitat a 32 s. Llegeix la resta al xat." :
                    read && realtime?.audio.isEmpty==true ? "Realtime només ha retornat text." : ""
            } catch is CancellationError {} catch {
                if token==id {
                    status=error.localizedDescription
                    if speaking {watch.enqueue("A"+status)}
                }
            }
        }
    }
    func prepareReview(_ notes:[Note],_ question:String,summary:Bool=false) {
        do {review=try NoteReview(notes,question:question,profile:profile,summary:summary)}
        catch {self.error=error.localizedDescription}
    }
    func performReview(_ request:NoteReview) {
        guard capture==nil,profile==request.provider,
              request.selections.allSatisfy({self.library.notes.contains($0)}) else {
            error="Els ajustos o la nota han canviat. Revisa la consulta."
            return
        }
        cancel();stopPlayback()
        let id=token,config=profile
        busy=true
        if !request.summary {tab=1}
        work=Task { [weak self] in
            guard let self else {return}
            defer {if token==id {busy=false;status=""}}
            var progress=0
            do {
                let result=try await request.run { query in
                    progress+=1
                    self.status="Analitzant · \(progress) de \(request.calls)"
                    return try await Assistant.ask(query,profile:config,history:[],memory:"",language:config.language)
                }
                try Task.checkCancellation()
                guard token==id else {return}
                guard request.selections.allSatisfy({self.library.notes.contains($0)}) else {
                    throw PocketError("El text ha canviat durant la consulta. Torna-hi.")
                }
                if request.summary,let i=library.notes.firstIndex(where:{$0.id==request.selections[0].id}) {
                    library.notes[i].summary=result
                } else {
                    library.turns.append(Turn(role:"user",content:request.question,localOnly:true))
                    let intro=request.partial ? "Resposta sobre fragments seleccionats\n\n" : ""
                    library.turns.append(Turn(role:"assistant",content:intro+result,localOnly:true,sources:request.selections.map(\.id)))
                }
                save()
            } catch is CancellationError {} catch {
                if token==id {self.error=error.localizedDescription}
            }
        }
    }
    func importFile(_ file:URL) {
        let access=file.startAccessingSecurityScopedResource()
        defer { if access {file.stopAccessingSecurityScopedResource()} }
        do {
            let ext=file.pathExtension.lowercased()
            let size=try file.resourceValues(forKeys:[.fileSizeKey]).fileSize ?? -1
            guard loaded,["ogg","wav"].contains(ext),size>0,size<=(ext=="ogg" ? 18000000 : 425000000)
            else {throw PocketError("Tria una nota WAV o Ogg de la Mica.")}
            let id=UUID(),name=id.uuidString+"."+ext
            let dest=root.appendingPathComponent(name)
            try FileManager.default.copyItem(at:file,to:dest)
            try FileManager.default.setAttributes([.posixPermissions:0o600],ofItemAtPath:dest.path)
            insert(Note(id:id,title:file.deletingPathExtension().lastPathComponent,date:Date(),file:name,marks:""))
        } catch { self.error=error.localizedDescription }
    }
    private func insert(_ note:Note) {
        library.notes.insert(note,at:0)
        selected=note.id
        save()
    }
    func url(_ note:Note)->URL { root.appendingPathComponent(note.file) }
    func preview(_ note:Note)->URL { root.appendingPathComponent("preview-"+note.id.uuidString+".wav") }
    func remove(_ note:Note) {
        cancel();stopPlayback()
        do {
            let file=url(note)
            if FileManager.default.fileExists(atPath:file.path) { try FileManager.default.removeItem(at:file) }
            try? FileManager.default.removeItem(at:preview(note))
            if found==note.id {found=nil;localResult=""}
            library.notes.removeAll { $0.id==note.id }
            selected=nil
            save()
        } catch { self.error=error.localizedDescription }
    }
    func stopPlayback() {
        player?.stop()
        player=nil
        playing=nil;playingReply=false
    }
    func audioPlayerDidFinishPlaying(_ player:AVAudioPlayer,successfully flag:Bool) {
        if self.player===player {stopPlayback()}
    }
    func seek(_ mark:Int) { player?.currentTime=TimeInterval(mark)/1000 }
    func audio(_ note:Note,transcribe:Bool=false) {
        guard capture==nil else {return}
        if playing==note.id && !transcribe {stopPlayback();return}
        stopPlayback();cancel()
        let id=token
        loadingNotes=true;noteStatus="Preparant l’àudio…"
        reading=Task {
            defer {if token==id {loadingNotes=false;noteStatus=""}}
            do {
                var file=url(note)
                if file.pathExtension=="ogg" {
                    let target=preview(note)
                    let source=file
                    let decode=Task.detached(priority:.userInitiated) { try Sound.unpack(source,to:target) }
                    try await withTaskCancellationHandler(operation:{ try await decode.value },onCancel:{ decode.cancel() })
                    file=target
                }
                try Task.checkCancellation()
                if transcribe {
                    noteStatus="Dictat local…"
                    let value=try await input.transcribe(file,language:profile.language) { progress in
                        self.noteStatus="Dictat local · \(progress)%"
                    }
                    try Task.checkCancellation()
                    if let i=library.notes.firstIndex(where:{$0.id==note.id}) {library.notes[i].transcript=value;library.notes[i].summary="";library.notes[i].lookup=false}
                } else {
                    let next=try AVAudioPlayer(contentsOf:file)
                    player=next
                    next.delegate=self
                    guard next.play() else { throw PocketError("No es pot reproduir la nota.") }
                    playing=note.id
                }
            } catch is CancellationError {} catch {
                if token==id {self.error=error.localizedDescription}
            }
        }
    }
}

extension Pocket {
    private func adoptCapture(_ file:URL,recovered:Bool=false) throws {
        let prefix="take-"
        guard file.lastPathComponent.hasPrefix(prefix),
              let id=UUID(uuidString:String(file.deletingPathExtension().lastPathComponent.dropFirst(prefix.count)))
        else {throw PocketError("El nom de la nota és incorrecte.")}
        let dest=root.appendingPathComponent(id.uuidString+".wav")
        let markerURL=file.appendingPathExtension("marks")
        if recovered {try Sound.repairTake(file)}
        let date=(try? file.resourceValues(forKeys:[.creationDateKey]))?.creationDate ?? Date()
        let title=(recovered ? "Nota recuperada · ":"Nota · ")+date.formatted(date:.abbreviated,time:.shortened)
        let flags=(try? String(contentsOf:markerURL,encoding:.utf8)) ?? ""
        try FileManager.default.moveItem(at:file,to:dest)
        let note=Note(id:id,title:title,date:date,file:dest.lastPathComponent,marks:flags)
        library.notes.insert(note,at:0)
        if save(){
            try? FileManager.default.removeItem(at:markerURL)
            if !recovered {tab=2;selected=note.id}
        }else{
            library.notes.removeAll{$0.id==id}
            try? FileManager.default.moveItem(at:dest,to:file)
            throw PocketError("La nota està pendent de recuperar quan hi hagi prou espai.")
        }
    }
    private func recoverCaptures() {
        let fs=FileManager.default
        for file in (try? fs.contentsOfDirectory(at:root,includingPropertiesForKeys:nil)) ?? [] {
            if file.lastPathComponent.hasPrefix("question-"),file.pathExtension=="wav" {try? fs.removeItem(at:file)}
            if file.lastPathComponent.hasPrefix("take-"),file.pathExtension=="wav" {
                do {try adoptCapture(file,recovered:true)}
                catch {self.error=error.localizedDescription}
            }
        }
    }
    func startCapture(_ source:Capture) {
        guard loaded,capture==nil,starting==nil else {return}
        let request=UUID(),destination=profile.identity
        starting=request
        cancel();stopPlayback()
        Task {
            defer { if starting==request {starting=nil} }
            let allowed=await AVCaptureDevice.requestAccess(for:.audio)
            guard starting==request else {return}
            guard allowed else {error="Permet l’ús del micròfon als ajustos del sistema.";return}
            let file=root.appendingPathComponent((source == .note ? "take-" : "question-")+request.uuidString+".wav")
            do {
                try Sound.activateMicrophone()
                let mic=try AVAudioRecorder(url:file,settings:Sound.captureSettings)
                mic.delegate=self
                guard mic.prepareToRecord() else {throw PocketError("No s’ha pogut preparar la gravació.")}
                try FileManager.default.setAttributes([.posixPermissions:0o600],ofItemAtPath:file.path)
                #if os(iOS)
                try FileManager.default.setAttributes([.protectionKey:FileProtectionType.completeUnlessOpen],ofItemAtPath:file.path)
                #endif
                guard mic.record(forDuration:source == .note ? 7200:24) else {throw PocketError("El micròfon no està disponible.")}
                questionProfile=source == .question ? destination:nil
                recorder=mic;capture=source;elapsed=0;bookmarks=[]
                meters=Task { [weak self,weak mic] in
                    while !Task.isCancelled {
                        try? await Task.sleep(nanoseconds:240_000_000)
                        guard !Task.isCancelled,let self,let mic,recorder===mic else {return}
                        let next=Int(mic.currentTime)
                        if elapsed != next {elapsed=next}
                    }
                }
            } catch {
                Sound.deactivateMicrophone()
                try? FileManager.default.removeItem(at:file)
                self.error=error.localizedDescription
            }
        }
    }
    func markCapture() {
        guard let mic=recorder,capture == .note,bookmarks.count<256 else {return}
        let milliseconds=Int(mic.currentTime*1000)
        guard milliseconds>0 else {return}
        let values=bookmarks+[milliseconds]
        do {
            try Data(values.map(String.init).joined(separator:"\n").utf8)
                .write(to:mic.url.appendingPathExtension("marks"),options:.atomic)
            bookmarks=values
        } catch {self.error="No s’ha pogut desar la marca."}
    }
    func stopCapture(discard:Bool=false) {
        starting=nil
        guard let mic=recorder,let previous=capture else {return}
        meters?.cancel();meters=nil
        mic.delegate=nil
        if mic.isRecording {mic.stop()}
        recorder=nil;capture=nil
        Sound.deactivateMicrophone()
        let file=mic.url
        do {
            if discard {
                try? FileManager.default.removeItem(at:file.appendingPathExtension("marks"))
                try FileManager.default.removeItem(at:file)
            } else if previous == .note {
                guard let length=try? file.resourceValues(forKeys:[.fileSizeKey]).fileSize,length>3244 else {
                    try? FileManager.default.removeItem(at:file)
                    try? FileManager.default.removeItem(at:file.appendingPathExtension("marks"))
                    throw PocketError("La nota és massa curta.")
                }
                try adoptCapture(file)
            } else {
                defer {try? FileManager.default.removeItem(at:file)}
                guard profile.identity==questionProfile else{
                    throw PocketError("Ha canviat l’assistent. S’ha descartat la pregunta.")
                }
                let samples=try Sound.question(file)
                tab=1
                answer(nil,pcm:samples,here:true)
            }
        } catch {self.error=error.localizedDescription}
    }
    func audioRecorderDidFinishRecording(_ recorder:AVAudioRecorder,successfully flag:Bool) {
        guard recorder===self.recorder else {return}
        // Never send an interrupted or timed-out question automatically.
        let interrupted=capture == .question
        stopCapture(discard:interrupted)
        if interrupted {status="Torn exhaurit. No s’ha enviat cap pregunta."}
        else if !flag {status="Gravació interrompuda. Comprova l’última nota."}
    }
    func audioRecorderEncodeErrorDidOccur(_ recorder:AVAudioRecorder,error:Error?) {
        guard recorder===self.recorder else {return}
        stopCapture(discard:capture == .question)
        self.error="Gravació interrompuda. Revisa l’espai lliure i el micròfon."
    }
    func background() {
        if capture == .question {stopCapture(discard:true)}
        starting=nil
        save()
    }
}
