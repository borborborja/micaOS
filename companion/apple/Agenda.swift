import Combine
import EventKit
import Foundation

struct AgendaCalendar:Identifiable,Sendable {
    let id:String,title:String,account:String
}
struct Appointment:Equatable,Sendable {
    let begin:Int64,end:Int64
    let allDay:Bool
    let title:String,place:String
    init?(_ from:Date,_ until:Date,_ allDay:Bool,_ what:String,_ whereAt:String,now:Date) {
        begin=Int64(from.timeIntervalSince1970)
        end=Int64(until.timeIntervalSince1970)+(until==from ? 60:0)
        guard begin>=1704067200,end<4102444800,end>begin,
              end>Int64(now.timeIntervalSince1970),from<now.addingTimeInterval(86400) else {return nil}
        self.allDay=allDay
        let text=Self.clean(what).clipped(58)
        title=text.isEmpty ? "Acte":text
        place=Self.clean(whereAt).clipped(118)
    }
    private static func clean(_ raw:String)->String {
        raw.precomposedStringWithCanonicalMapping.components(separatedBy:.controlCharacters).joined(separator:" ").trim
    }
    func packet(_ token:Int,_ index:Int)->String {
        let header="E+\(token),\(index),\(begin),\(end),\(allDay ? 1:0)\t\(title)\t"
        return header+place.clipped(max(0,172-header.utf8.count))
    }
}
struct DayAgenda:Sendable {
    let at:Date
    let items:[Appointment]
    let zone:TimeZone
    init(_ available:[Appointment],at:Date,zone:TimeZone = .current) {
        self.at=at;self.zone=zone
        items=Array(available.sorted { a,b in
            if a.allDay != b.allDay {return !a.allDay}
            return (a.begin,a.title,a.end,a.place)<(b.begin,b.title,b.end,b.place)
        }.prefix(10))
    }
    static let leads=[0,5,10,15,30]
    func commands(_ token:Int,lead:Int=0)->[String] {
        let suffix=lead>0 && Self.leads.contains(lead) && !items.isEmpty ? ",\(lead)":""
        return ["C+\(token),\(items.count)"+suffix]+items.enumerated().map { $1.packet(token,$0) }+["C=\(token)"]
    }
    func voice(_ lang:String,now:Date,kind:String="a")->String {
        var cal=Calendar(identifier:.gregorian)
        cal.timeZone=zone
        guard let next=cal.date(byAdding:.day,value:1,to:cal.startOfDay(for:now)) else {return ""}
        let long=["en":"All day","es":"Todo el día","ca":"Tot el dia","it":"Tutto il giorno"][lang] ?? "Tot el dia"
        let time=DateFormatter()
        time.locale=Locale(identifier:"en_US_POSIX");time.timeZone=zone;time.dateFormat="HH:mm"
        if kind=="j" || kind=="o" {
            let at=Int64(now.timeIntervalSince1970)
            var current=[String]()
            for row in items where !row.allDay && row.end>at {
                let subject=row.title+(row.place.isEmpty ? "":", "+row.place)
                if kind=="j" && row.begin>at {
                    let minutes=(row.begin-at+59)/60
                    let ahead=minutes>60 ? "":", "+LocalAction.say("nextSoon",lang)+" \(minutes) " +
                        LocalAction.say(minutes==1 ? "nextMinute":"nextMinutes",lang)
                    let date=Date(timeIntervalSince1970:Double(row.begin))
                    let relative=LocalAction.say(date<next ? "nextToday":"nextTomorrow",lang)
                    return relative+" "+time.string(from:date)+ahead+". "+subject+"."
                }
                if kind=="o" && row.begin<=at {
                    let end=time.string(from:Date(timeIntervalSince1970:Double(row.end)))
                    current.append(subject+", "+LocalAction.say("until",lang)+" "+end)
                }
            }
            return current.isEmpty ? LocalAction.say(kind,lang):current.joined(separator:". ")
        }
        return items.compactMap { row -> String? in
            guard row.end>Int64(now.timeIntervalSince1970),row.begin<Int64(next.timeIntervalSince1970) else {return nil}
            let start=Date(timeIntervalSince1970:Double(row.begin))
            return (row.allDay ? long:time.string(from:start))+" "+row.title
        }.joined(separator:", ")
    }
}
protocol AgendaProvider:Sendable {
    var permitted:Bool {get}
    func calendars()async throws->[AgendaCalendar]
    func read(_ ids:Set<String>,locations:Bool)async throws->DayAgenda
}
// Keep EventKit objects and synchronous fetches off the UI thread.
actor EventKitAgenda:AgendaProvider {
    private lazy var store=EKEventStore()
    nonisolated var permitted:Bool { EKEventStore.authorizationStatus(for:.event) == .fullAccess }
    func calendars()async throws->[AgendaCalendar] {
        guard try await store.requestFullAccessToEvents(),permitted else {
            throw PocketError("Permet l’accés als calendaris als ajustos del sistema.")
        }
        return store.calendars(for:.event).map {
            AgendaCalendar(id:$0.calendarIdentifier,title:$0.title,account:$0.source?.title ?? "")
        }.sorted { ($0.title,$0.account)<($1.title,$1.account) }
    }
    func read(_ ids:Set<String>,locations:Bool)async throws->DayAgenda {
        guard permitted else {throw PocketError("Torna a autoritzar els calendaris.")}
        let now=Date(),end=now.addingTimeInterval(86400)
        let chosen=store.calendars(for:.event).filter {ids.contains($0.calendarIdentifier)}
        // Passing nil would expand to calendars the user did not select.
        guard !chosen.isEmpty else {return DayAgenda([],at:now)}
        let filter=store.predicateForEvents(withStart:now,end:end,calendars:chosen)
        let items=store.events(matching:filter).compactMap { event -> Appointment? in
            guard let start=event.startDate,let finish=event.endDate,
                  event.status != .canceled,ids.contains(event.calendar.calendarIdentifier),
                  event.attendees?.contains(where:{$0.isCurrentUser && $0.participantStatus == .declined}) != true else {return nil}
            return Appointment(start,finish,event.isAllDay,event.title ?? "",locations ? event.location ?? "":"",now:now)
        }
        return DayAgenda(items,at:now)
    }
}
@MainActor protocol AgendaLink:AnyObject {
    var peer:UUID? {get}
    func sendCalendar(_ batch:[String],confirm:@escaping (Bool)->Void)
    func flushCalendar(clear:Bool)
}
@MainActor final class AgendaSync:ObservableObject {
    private weak var link:AgendaLink?
    private let provider:AgendaProvider
    private let prefs:UserDefaults
    private var target:UUID?
    private var task:Task<Void,Never>?,periodic:Task<Void,Never>?,choice:Task<Void,Never>?
    private var listener:AnyCancellable?
    private var last:DayAgenda?
    private var generation=UUID()
    private var serial=0
    @Published private(set) var chosen:Set<String>
    @Published private(set) var locations:Bool
    @Published private(set) var lead:Int
    @Published private(set) var choices:[AgendaCalendar]?
    @Published private(set) var status=""
    @Published private(set) var loading=false
    var active:Bool { target != nil && link?.peer==target && !chosen.isEmpty && provider.permitted }
    var mode:String {active ? "Sincronització automàtica activa":target==nil ? "Enviament manual":"Automàtica amb el rellotge autoritzat"}
    init(_ link:AgendaLink,provider:AgendaProvider=EventKitAgenda(),prefs:UserDefaults = .standard) {
        self.link=link;self.provider=provider;self.prefs=prefs
        chosen=Set(prefs.stringArray(forKey:"agendaCalendars") ?? [])
        locations=prefs.bool(forKey:"agendaPlace")
        let minutes=prefs.integer(forKey:"agendaLead")
        lead=DayAgenda.leads.contains(minutes) ? minutes:0
        target=prefs.string(forKey:"agendaPeer").flatMap(UUID.init(uuidString:))
    }
    deinit { task?.cancel();periodic?.cancel();choice?.cancel() }
    func list() {
        guard !loading else {return}
        loading=true;status=""
        choice=Task { [weak self,provider] in
            do {
                let sources=try await provider.calendars()
                guard !Task.isCancelled,let self else {return}
                self.choices=sources
            } catch {
                if !Task.isCancelled { self?.status=error.localizedDescription }
            }
            if !Task.isCancelled {self?.loading=false}
        }
    }
    func cancelEdit(){choice?.cancel();loading=false;choices=nil}
    func configure(_ ids:Set<String>,place:Bool,automatic:Bool,minutes:Int=0) {
        cancelEdit();reset(clear:true)
        chosen=ids;locations=place
        lead = !ids.isEmpty && DayAgenda.leads.contains(minutes) ? minutes:0
        prefs.set(lead,forKey:"agendaLead")
        target=automatic && !ids.isEmpty ? link?.peer:nil
        prefs.set(Array(ids),forKey:"agendaCalendars");prefs.set(place,forKey:"agendaPlace")
        prefs.set(target?.uuidString,forKey:"agendaPeer")
        if target != nil {connect()}
        else {status=ids.isEmpty ? "Agenda desactivada.":"Enviament manual de l’agenda."}
    }
    func retire(){configure([],place:false,automatic:false)}
    private func reset(clear:Bool) {
        generation=UUID();last=nil
        task?.cancel();periodic?.cancel();listener=nil
        link?.flushCalendar(clear:clear)
    }
    private func revoke(){
        target=nil;prefs.removeObject(forKey:"agendaPeer");reset(clear:true)
        status="Cal permís de calendari. S’ha aturat la sincronització."
    }
    func disconnect(){reset(clear:false);cancelEdit();status=""}
    func connect(){
        guard let target,link?.peer==target else {return}
        guard provider.permitted else {revoke();return}
        listener=NotificationCenter.default.publisher(for:.EKEventStoreChanged)
            .debounce(for:.milliseconds(900),scheduler:RunLoop.main)
            .sink { [weak self] _ in self?.refresh() }
        refresh()
    }
    func resume(){
        if !provider.permitted && (last != nil || (target != nil && link?.peer==target)) {revoke();return}
        if active {connect()}
    }
    func unlocked(){if active {last=nil;refresh()}}
    func refresh(manual:Bool=false) {
        guard let peer=link?.peer else {status="Primer connecta el rellotge.";return}
        guard manual || target==peer else {return}
        guard provider.permitted else {revoke();return}
        guard !chosen.isEmpty else {status="Tria els calendaris que vols enviar.";return}
        generation=UUID();task?.cancel();periodic?.cancel()
        let current=generation
        if active {
            periodic=Task { [weak self] in
                try? await Task.sleep(for:.seconds(600))
                if !Task.isCancelled {self?.refresh()}
            }
        }
        if manual {status="Llegint els calendaris triats…"}
        task=Task { [weak self,provider,chosen,locations] in
            do {
                let day=try await provider.read(chosen,locations:locations)
                guard !Task.isCancelled,let self,self.generation==current,let link=self.link,link.peer==peer else {return}
                guard provider.permitted else {self.revoke();return}
                if !manual && self.last?.items==day.items {self.last=day;return}
                self.serial=self.serial==Int(Int32.max) ? 1:self.serial+1
                link.sendCalendar(day.commands(self.serial,lead:self.lead)) { [weak self,weak link] ok in
                    guard let self,self.generation==current,link?.peer==peer else {return}
                    guard ok else {self.last=nil;self.status="Sense confirmació. Desbloqueja la Mica i torna-hi.";return}
                    self.last=day
                    let n=day.items.count
                    self.status="Agenda sincronitzada · "+(n==0 ? "cap cita":n==1 ? "1 cita":"\(n) cites")
                }
            } catch {
                guard !Task.isCancelled,let self,self.generation==current else {return}
                if !provider.permitted {self.revoke();return}
                self.status="No s’ha pogut actualitzar l’agenda. Revisa els calendaris."
            }
        }
    }
    func voice(_ lang:String,kind:String="a")->String {
        guard provider.permitted,link?.peer != nil,let last,abs(last.at.timeIntervalSinceNow)<86400,last.zone==TimeZone.current
            else {return LocalAction.say("a",lang)}
        return last.voice(lang,now:Date(),kind:kind)
    }
}
