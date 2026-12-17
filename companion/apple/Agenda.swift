import Combine
import EventKit
import Foundation

struct AgendaCalendar:Identifiable,Sendable {
    let id:String,title:String,account:String
}
struct Appointment:Equatable,Sendable {
    let begin:Int64,end:Int64
    let allDay:Bool
    let title:String,place:String,source:String
    let color:Int
    init?(_ from:Date,_ until:Date,_ allDay:Bool,_ what:String,_ whereAt:String,now:Date,expanded:Bool=false,color:Int=0,source:String="") {
        begin=Int64(from.timeIntervalSince1970)
        end=Int64(until.timeIntervalSince1970)+(until==from ? 60:0)
        guard begin>=1704067200,end<4102444800,end>begin,
              expanded || (end>Int64(now.timeIntervalSince1970) && from<now.addingTimeInterval(86400)) else {return nil}
        self.allDay=allDay;self.color=color&7;self.source=Self.clean(source).clipped(68)
        let text=Self.clean(what).clipped(58)
        title=text.isEmpty ? "Acte":text
        place=Self.clean(whereAt).clipped(118)
    }
    private static func clean(_ raw:String)->String {
        raw.precomposedStringWithCanonicalMapping.components(separatedBy:.controlCharacters).joined(separator:" ").trim
    }
    func packet(_ token:Int,_ index:Int,full:Bool=false)->String {
        let flags=(allDay ? 1:0)+(full ? color*2:0)
        let header="E+\(token),\(index),\(begin),\(end),\(flags)\t\(title)\t"
        return header+place.clipped(min(full ? 71:118,max(0,172-header.utf8.count)))
    }
}
struct DayAgenda:Sendable {
    let at:Date
    let items:[Appointment]
    let zone:TimeZone
    let from:Int64,to:Int64
    let range:[Appointment],preview:[Appointment]
    let partial:Bool,previewPartial:Bool,stale:Bool
    static func interval(_ date:Date,zone:TimeZone)->(Int64,Int64) {
        var calendar=Calendar(identifier:.gregorian)
        calendar.timeZone=zone
        let today=calendar.startOfDay(for:date)
        func day(_ n:Int)->Int64 {
            Int64((calendar.date(byAdding:.day,value:n,to:today) ?? today).timeIntervalSince1970)
        }
        return (max(1704067200,day(-14)),min(4102444799,day(76)))
    }
    init(_ available:[Appointment],at:Date,zone:TimeZone = .current,incomplete:Bool=false,stale:Bool=false) {
        self.at=at;self.zone=zone;self.stale=stale
        let (start,stop)=Self.interval(at,zone:zone)
        from=start;to=stop
        let current=Int64(at.timeIntervalSince1970)
        var seen=Set<String>()
        let unique=available.filter { event in
            event.begin<stop && event.end>start &&
            seen.insert("\(event.begin)/\(event.end)/\(event.allDay)/\(event.title.lowercased())").inserted
        }
        func earlier(_ a:Appointment,_ b:Appointment)->Bool {
            (a.begin,a.end,a.title)<(b.begin,b.end,b.title)
        }
        let future=unique.filter{$0.end>current}.sorted(by:earlier)
        let past=unique.filter{$0.end<=current}.sorted(by:earlier)
        let ordered=future+past.reversed()
        range=Array(ordered.prefix(96)).sorted(by:earlier)
        preview=ordered.count>96 ? Array(ordered.prefix(512)).sorted(by:earlier):range
        previewPartial=incomplete || unique.count>512
        partial=incomplete || unique.count>96
        items=Array(future.filter{$0.begin<current+86400}.sorted { a,b in
            if a.allDay != b.allDay {return !a.allDay}
            return (a.begin,a.title,a.end,a.place)<(b.begin,b.title,b.end,b.place)
        }.prefix(10))
    }
    static let leads=[0,5,10,15,30]
    func commands(_ token:Int,lead:Int=0,full:Bool=false)->[String] {
        if full {
            let time=Self.leads.contains(lead) ? lead:0
            let header="C*\(token),\(range.count),\(time),\(from),\(to),\(partial ? 1:0)"
            return [header]+range.enumerated().map{$1.packet(token,$0,full:true)}+["C=\(token)"]
        }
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
        let now=Date()
        let (first,last)=DayAgenda.interval(now,zone:.current)
        let chosen=store.calendars(for:.event).filter {ids.contains($0.calendarIdentifier)}
        // Passing nil would expand to calendars the user did not select.
        guard !chosen.isEmpty else {return DayAgenda([],at:now)}
        let filter=store.predicateForEvents(withStart:Date(timeIntervalSince1970:Double(first)),
            end:Date(timeIntervalSince1970:Double(last)),calendars:chosen)
        let order=chosen.sorted { ($0.title,$0.calendarIdentifier)<($1.title,$1.calendarIdentifier) }.map(\.calendarIdentifier)
        let items=store.events(matching:filter).compactMap { event -> Appointment? in
            guard let start=event.startDate,let finish=event.endDate,
                  event.status != .canceled,ids.contains(event.calendar.calendarIdentifier),
                  event.attendees?.contains(where:{$0.isCurrentUser && $0.participantStatus == .declined}) != true else {return nil}
            return Appointment(start,finish,event.isAllDay,event.title ?? "",locations ? event.location ?? "":"",now:now,
                expanded:true,color:order.firstIndex(of:event.calendar.calendarIdentifier) ?? 0,source:event.calendar.title)
        }
        return DayAgenda(items,at:now)
    }
}
@MainActor protocol AgendaLink:AnyObject {
    var peer:UUID? {get}
    var extendedCalendar:Bool {get}
    func sendCalendar(_ batch:[String],confirm:@escaping (Bool)->Void)
    func flushCalendar(clear:Bool)
}
extension AgendaLink { var extendedCalendar:Bool {false} }
@MainActor final class AgendaSync:ObservableObject {
    lazy var page=CalendarPage(self,prefs:prefs)
    var peer:UUID? {link?.peer}
    var subscribed:Bool {prefs.bool(forKey:"calendarEnabled")}
    var allowed:Bool {chosen.isEmpty || provider.permitted}
    private var configured:Bool {!chosen.isEmpty || subscribed}
    private weak var link:AgendaLink?
    private let provider:AgendaProvider
    private let prefs:UserDefaults
    private var target:UUID?
    private var task:Task<Void,Never>?,periodic:Task<Void,Never>?,choice:Task<Void,Never>?
    private var listener:AnyCancellable?
    private var last:DayAgenda?
    private var shared=false
    private var generation=UUID()
    private var serial=0
    @Published private(set) var chosen:Set<String>
    @Published private(set) var locations:Bool
    @Published private(set) var lead:Int
    @Published private(set) var choices:[AgendaCalendar]?
    @Published private(set) var status="" {didSet{if !status.isEmpty {page.showStatus(status)}}}
    @Published private(set) var loading=false
    var active:Bool { target != nil && link?.peer==target && configured && allowed }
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
        cancelEdit()
        let withdraw = !ids.isSuperset(of:chosen) || (locations && !place) || (active && !automatic) || (ids.isEmpty && !subscribed)
        reset(clear:shared && withdraw)
        chosen=ids;locations=place
        lead = configured && DayAgenda.leads.contains(minutes) ? minutes:0
        prefs.set(lead,forKey:"agendaLead")
        target=automatic && configured ? link?.peer:nil
        prefs.set(Array(ids),forKey:"agendaCalendars");prefs.set(place,forKey:"agendaPlace")
        prefs.set(target?.uuidString,forKey:"agendaPeer")
        if target != nil {connect()}
        else {status=configured ? "Enviament manual de l’agenda.":"Agenda desactivada."}
    }
    func retire(){
        reset(clear:true);target=nil;prefs.removeObject(forKey:"agendaPeer")
        lead=0;prefs.set(0,forKey:"agendaLead")
        status="S’ha demanat retirar les cites i s’ha aturat la sincronització."
    }
    func modified(withdraw:Bool){
        if !configured {
            target=nil;prefs.removeObject(forKey:"agendaPeer")
        }
        reset(clear:shared && withdraw);objectWillChange.send()
        if active {connect()}
    }
    func preview() async throws->DayAgenda {
        let old=chosen
        if old.isEmpty{return DayAgenda([],at:Date())}
        guard allowed else {throw PocketError("Cal permís per llegir els calendaris.")}
        let day=try await provider.read(old,locations:locations)
        guard old==chosen,allowed else {throw PocketError("Revisa la selecció de calendaris.")}
        return day
    }
    private func reset(clear:Bool) {
        generation=UUID();last=nil
        task?.cancel();periodic?.cancel();listener=nil
        if clear {shared=false}
        link?.flushCalendar(clear:clear)
    }
    private func revoke(){
        target=nil;prefs.removeObject(forKey:"agendaPeer");reset(clear:true)
        status="Cal permís de calendari. S’ha aturat la sincronització."
    }
    func disconnect(){shared=false;reset(clear:false);cancelEdit();status=""}
    func connect(){
        guard let target,link?.peer==target else {return}
        guard allowed else {revoke();return}
        listener=NotificationCenter.default.publisher(for:.EKEventStoreChanged)
            .debounce(for:.milliseconds(900),scheduler:RunLoop.main)
            .sink { [weak self] _ in self?.refresh() }
        refresh()
    }
    func resume(){
        if !allowed && (last != nil || (target != nil && link?.peer==target)) {revoke();return}
        if active {connect()}
    }
    func unlocked(){if active {last=nil;refresh()}}
    func refresh(manual:Bool=false) {
        guard let peer=link?.peer else {status="Primer connecta el rellotge.";return}
        guard manual || target==peer else {return}
        guard allowed else {revoke();return}
        guard configured else {status="Tria els calendaris que vols enviar.";return}
        generation=UUID();task?.cancel();periodic?.cancel()
        let current=generation
        if active {
            periodic=Task { [weak self] in
                try? await Task.sleep(for:.seconds(600))
                if !Task.isCancelled {self?.refresh()}
            }
        }
        if manual {status="Llegint els calendaris triats…"}
        task=Task { [weak self,provider,chosen,locations,subscribed,page] in
            do {
                let remote=try await subscribed ? page.snapshot(locations:locations) : nil
                try Task.checkCancellation()
                let own=try await chosen.isEmpty ? DayAgenda([],at:Date()):provider.read(chosen,locations:locations)
                let day=DayAgenda(own.range+(remote?.range ?? []),at:own.at,zone:own.zone,
                    incomplete:own.partial || (remote?.partial ?? false),stale:remote?.stale ?? false)
                guard !Task.isCancelled,let self,self.generation==current,let link=self.link,link.peer==peer else {return}
                guard self.allowed else {self.revoke();return}
                if !manual,let prev=self.last,prev.items==day.items,prev.range==day.range,prev.from==day.from,
                    prev.partial==day.partial,prev.stale==day.stale {self.last=day;return}
                let full=link.extendedCalendar
                self.serial=self.serial==Int(Int32.max) ? 1:self.serial+1
                self.shared=true
                link.sendCalendar(day.commands(self.serial,lead:self.lead,full:full)) { [weak self,weak link] ok in
                    guard let self,self.generation==current,link?.peer==peer else {return}
                    guard ok else {self.last=nil;self.status="Sense confirmació. Desbloqueja la Mica i torna-hi.";return}
                    self.last=day
                    let n=full ? day.range.count:day.items.count
                    self.status="Agenda sincronitzada · "+(n==0 ? "cap cita":n==1 ? "1 cita":"\(n) cites")
                    if !full {self.status+=" · Només Avui. Actualitza la Mica per veure més dies."}
                    else if day.stale {self.status+=" · Amb dades de l’última lectura."}
                    else if day.partial {self.status+=" · Dades parcials."}
                }
            } catch {
                guard !Task.isCancelled,let self,self.generation==current else {return}
                if !self.allowed {self.revoke();return}
                self.status="No s’ha pogut actualitzar l’agenda. Revisa els calendaris."
            }
        }
    }
    func voice(_ lang:String,kind:String="a")->String {
        guard allowed,link?.peer != nil,let last,abs(last.at.timeIntervalSinceNow)<86400,last.zone==TimeZone.current
            else {return LocalAction.say("a",lang)}
        return last.voice(lang,now:Date(),kind:kind)
    }
}
