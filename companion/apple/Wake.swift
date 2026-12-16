import Foundation
import Combine
import UserNotifications
import CryptoKit
#if canImport(AlarmKit) && os(iOS) && (!targetEnvironment(macCatalyst) || MICA_CHECK_ALARMKIT)
import AlarmKit
import ActivityKit
import AppIntents
import SwiftUI
#endif

struct WakeEvent:Hashable,Codable,Identifiable,Sendable {
    let slot:Int
    let time:Int
    var id:String {"\(slot),\(time)"}
    var date:Date {Date(timeIntervalSince1970:Double(time))}
    init(_ slot:Int,_ time:Int){ self.slot=slot;self.time=time }
    init?(_ raw:String){
        let s=raw.split(separator:",",omittingEmptySubsequences:false)
        guard s.count==2,let slot=Int(s[0]),(0..<8).contains(slot),
              let stamp=Int(s[1]),WakePlan.valid(stamp),raw=="\(slot),\(stamp)" else{return nil}
        self.init(slot,stamp)
    }
}

struct WakePlan:Equatable,Sendable {
    static let zones=["Europe/Madrid","UTC","Europe/London","America/New_York",
                      "America/Los_Angeles","Asia/Tokyo","Australia/Sydney","America/Chicago"]
    static let sounds=["Campana","Albada","Pols","Només pantalla"]
    let raw:String
    let revision:UInt32
    let zone:TimeZone
    let minute:Int
    let enabled:Bool
    let sound:Int
    let at:[Int]
    static func valid(_ stamp:Int)->Bool{(1704067200..<4102444800).contains(stamp)}
    init?(_ text:String){
        guard text.first=="=",text.utf8.count<=144 else{return nil}
        let parts=text.dropFirst().split(separator:",",omittingEmptySubsequences:false)
        guard parts.count==13,parts.allSatisfy({ (1...10).contains($0.utf8.count) &&
            $0.utf8.allSatisfy({(48...57).contains($0)}) }) else{return nil}
        let f=parts.compactMap{UInt32($0)}
        guard f.count==13,f[1]<8,f[2]<1440,f[3]<2,f[4]<4,
              let z=TimeZone(identifier:Self.zones[Int(f[1])]) else{return nil}
        at=f.dropFirst(5).map{Int($0)}
        guard at.allSatisfy({$0==0 || Self.valid($0)}),f[3]==1 || at[0]==0 else{return nil}
        var hash=UInt32(2166136261)
        for t in f.dropFirst(5){hash=(hash^t) &* 16777619}
        hash=((hash^f[2]) &* 16777619) ^ (f[1]<<4) ^ (f[4]<<1) ^ f[3]
        guard hash | 0x80000000 == f[0] else{return nil}
        raw=text;revision=f[0];minute=Int(f[2]);zone=z;enabled=f[3] != 0;sound=Int(f[4])
    }
    var calendar:Calendar{var c=Calendar(identifier:.gregorian);c.timeZone=zone;return c}
    var hour:String{String(format:"%02d:%02d",minute/60,minute%60)}
    func label(_ stamp:Int)->String{
        let d=calendar.dateComponents([.hour,.minute,.day,.month],from:Date(timeIntervalSince1970:Double(stamp)))
        return String(format:"%02d/%02d · %02d:%02d",d.day ?? 0,d.month ?? 0,d.hour ?? 0,d.minute ?? 0)
    }
    // Fixed UTC occurrences avoid firing at a second local time during a fold.
    func events(now:Int,done:[Int],later:[Int])->[WakeEvent]{
        guard done.count==8,later.count==8 else{return []}
        var result=Set<WakeEvent>()
        for i in at.indices{
            if at[i]>max(now-60,done[i]) {result.insert(WakeEvent(i,at[i]))}
            if later[i]>max(now-60,done[i]) {result.insert(WakeEvent(i,later[i]))}
        }
        if enabled,at[0]>0 {
            let cal=calendar
            let first=cal.startOfDay(for:Date(timeIntervalSince1970:Double(at[0])))
            let today=cal.startOfDay(for:Date(timeIntervalSince1970:Double(now)))
            for i in 0..<14 {
                guard let day=cal.date(byAdding:.day,value:i,to:today),day>first,
                      let d=cal.date(bySettingHour:minute/60,minute:minute%60,second:0,of:day,
                                     matchingPolicy:.strict,repeatedTimePolicy:.first,direction:.forward),
                      cal.isDate(day,inSameDayAs:d) else{continue}
                let t=Int(d.timeIntervalSince1970)
                if t>max(now-60,done[0]),Self.valid(t){result.insert(WakeEvent(0,t))}
            }
        }
        return result.sorted{($0.time,$0.slot)<($1.time,$1.slot)}
    }
}

enum WakeMode:String,CaseIterable,Codable,Identifiable {
    case watch="Només al rellotge", alarm="Alarma de l’iPhone", sound="Avís amb so", visual="Avís visual"
    var id:String{rawValue}
    static var choices:[Self] {
        #if canImport(AlarmKit) && os(iOS) && (!targetEnvironment(macCatalyst) || MICA_CHECK_ALARMKIT)
        if #available(iOS 26,*) {return [.watch,.alarm,.sound,.visual]}
        #endif
        return [.watch,.sound,.visual]
    }
}
@MainActor protocol WakeChannel:AnyObject {
    var peer:UUID?{get}
    @discardableResult func sendWake(_ message:String)->Bool
}
private struct WakeRecord:Codable {
    var peer:UUID?
    var token:String=""
    var raw:String=""
    var mode:WakeMode = .watch
    var done=[Int](repeating:0,count:8),later=[Int](repeating:0,count:8)
    var pending:WakeEvent?
    var until=0
}
@MainActor final class WakeSync:ObservableObject {
    private static let key="mica.wake.v1"
    private static weak var current:WakeSync?
    private weak var link:WakeChannel?
    private let prefs:UserDefaults
    private var data=WakeRecord()
    private var enroll:UUID?
    private var requested=""
    private var approvalTimeout:Task<Void,Never>?
    private var notificationTask:Task<Void,Never>?
    private var resend:Task<Void,Never>?
    @Published private(set) var plan:WakePlan?
    @Published private(set) var online=false
    @Published private(set) var busy=false
    @Published private(set) var notice=""
    @Published private(set) var warning=""
    @Published private(set) var mode:WakeMode = .watch
    private var clock:()->Int
    var paired:Bool{data.peer != nil}
    var events:[WakeEvent]{plan?.events(now:clock(),done:data.done,later:data.later) ?? []}
    init(_ link:WakeChannel?,defaults:UserDefaults = .standard,now:@escaping ()->Int={Int(Date().timeIntervalSince1970)}){
        self.link=link;prefs=defaults;clock=now
        if let bytes=prefs.data(forKey:Self.key),let state=try? JSONDecoder().decode(WakeRecord.self,from:bytes),
           state.done.count==8,state.later.count==8,state.token.count==16,
           state.token.allSatisfy({$0.isHexDigit}),UInt64(state.token,radix:16) != nil,
           state.pending.map({(0..<8).contains($0.slot) && WakePlan.valid($0.time)}) ?? true,
           let saved=WakePlan(state.raw) {
            data=state;plan=saved;mode=state.mode
        }
    }
    func activate() {
        Self.current=self
        if paired && mode != .watch {
            WakeOutput.configureNotifications()
            refresh()
        }
    }
    private func persist(){
        if paired,let content=try? JSONEncoder().encode(data){prefs.set(content,forKey:Self.key)}
        else{prefs.removeObject(forKey:Self.key)}
    }
    private func refresh(){
        persist()
        let next=events,choice=mode
        let previous=notificationTask
        previous?.cancel()
        if choice == .watch && previous==nil && !prefs.bool(forKey:"mica.wake.scheduled"){return}
        notificationTask=Task { [weak self] in
            await previous?.value
            guard let self,!Task.isCancelled else{return}
            if choice != .watch {prefs.set(true,forKey:"mica.wake.scheduled")}
            do {
                try await WakeOutput.replace(next,mode:choice)
                if choice == .watch {prefs.removeObject(forKey:"mica.wake.scheduled")}
                if !Task.isCancelled{warning=""}
            } catch {
                if !Task.isCancelled{warning="No s’han pogut programar tots els avisos. Revisa els permisos i l’espai del sistema."}
            }
        }
    }
    func select(_ proposed:WakeMode) async {
        guard paired,WakeMode.choices.contains(proposed),let peer=data.peer else{return}
        if proposed != .watch {
            do {
                guard try await WakeOutput.permission(proposed) else{
                    warning="Cal donar permís als ajustos del sistema.";return
                }
            } catch {warning="El sistema no pot activar aquesta modalitat.";return}
        }
        guard peer==data.peer else{return}
        data.mode=proposed;mode=proposed;warning="";refresh()
    }
    func disconnect() {
        approvalTimeout?.cancel();resend?.cancel()
        requested="";enroll=nil;busy=false;online=false;notice=""
    }
    func connect(){
        disconnect()
        if paired,link?.peer==data.peer {send("U:"+data.token)}
    }
    func pair(){
        guard !busy,let peer=link?.peer else{notice="Connecta la Mica per compartir les alarmes.";return}
        if paired{connect();return}
        let secret=UInt64.random(in:1...UInt64.max)
        requested=String(format:"%016llx",secret)
        enroll=peer
        notice=String(format:"Comprova el codi %06d al rellotge i toca Vincula.",Int(secret%1000000))
        send("U?"+requested)
    }
    func unlink(notify:Bool=true){
        if notify && paired && data.peer==link?.peer {link?.sendWake("U-"+data.token)}
        disconnect();data=WakeRecord();plan=nil;mode = .watch;warning=""
        refresh()
        notice="Desvinculades. Les alarmes del rellotge es conserven."
    }
    func failed(_ message:String){
        approvalTimeout?.cancel()
        requested="";enroll=nil;busy=false;notice=message
    }
    private func send(_ line:String){
        guard link?.sendWake(line)==true else{failed("Comprova la connexió i la versió de micaOS.");return}
        approvalTimeout?.cancel();busy=true
        let seconds=enroll != nil ? 47:7
        approvalTimeout=Task { [weak self] in
            try? await Task.sleep(for:.seconds(seconds))
            if !Task.isCancelled{self?.failed("Sense resposta. Desbloqueja la Mica i torna-hi.")}
        }
    }
    func edit(_ op:String,revision:UInt32) {
        guard !busy,online,data.peer==link?.peer,revision==plan?.revision,let kind=op.first,
              "=+~x".contains(kind) else{notice="Revisa les hores i la connexió abans de continuar.";return}
        notice="Esperant confirmació…"
        send("U\(kind)\(revision),"+op.dropFirst())
    }
    private func reconcile(){
        resend?.cancel()
        guard online,let event=data.pending,abs(clock()-event.time)<=75 else{return}
        let line=data.until==0 ? "US"+event.id:"UZ"+event.id+",\(data.until)"
        resend=Task { [weak self] in
            for _ in 0..<5{
                guard let self,!Task.isCancelled,data.pending==event,data.peer==link?.peer,online else{return}
                link?.sendWake(line)
                try? await Task.sleep(for:.milliseconds(900))
            }
        }
    }
    private func record(_ event:WakeEvent,until:Int,local:Bool) {
        if event.slot>0 || until>0 {data.later[event.slot==0 ? 7:event.slot]=until}
        data.done[event.slot]=event.time
        if local{data.pending=event;data.until=until}
        else if data.pending==event{data.pending=nil;data.until=0}
        notice=until==0 ? "Alarma aturada.":"Alarma ajornada cinc minuts."
        refresh()
        if local{reconcile()}
    }
    func finish(_ event:WakeEvent,later:Bool) {
        let age=clock()-event.time
        guard paired,age >= -2,age<=90,(0..<8).contains(event.slot),
              events.contains(event)||plan?.at[event.slot]==event.time,data.done[event.slot] != event.time else{return}
        record(event,until:later ? clock()+300:0,local:true)
    }
    static func handle(_ key:String,later:Bool)async{
        guard let e=WakeEvent(key) else{return}
        let sync=current ?? WakeSync(nil)
        sync.finish(e,later:later)
        await sync.notificationTask?.value
    }
    func packet(_ text:String){
        let firstPair=enroll != nil && link?.peer==enroll && requested.count==16
        guard firstPair || (paired && link?.peer==data.peer) else{return}
        if text.hasPrefix("S") || text.hasPrefix("Z"){
            guard !firstPair,text.utf8.count<=24,let end=text.lastIndex(of:","),
                  let event=WakeEvent(String(text.dropFirst().prefix(12))),
                  String(text.prefix(upTo:end).dropFirst())==event.id,
                  let delay=Int(text[text.index(after:end)...]),delay>=0,delay<4102444800,
                  abs(clock()-event.time)<=90,
                  text.first=="S" ? delay==0 : (200...309).contains(delay-clock()) else{return}
            if events.contains(event) || data.pending==event ||
                (plan?.at[event.slot]==event.time && data.done[event.slot] != event.time){
                resend?.cancel()
                record(event,until:delay,local:false)
            }
            link?.sendWake("UA"+event.id)
            return
        }
        if text.first=="!" {
            switch text {
            case "!confirm","!late":break
            case "!no":failed("El rellotge no ha autoritzat les alarmes.")
            case "!off":unlink(notify:false)
            case "!time":failed("Revisa la data i l’hora. Aquesta hora podria no existir.")
            case "!full":failed("Les sis places d’alarmes i avisos estan ocupades.")
            case "!changed":failed("Els horaris han canviat. Revisa’ls i torna-hi.")
            case "!duplicate":failed("Ja hi ha una alarma a aquesta hora.")
            default:failed("No s’ha pogut desar. Comprova el bloqueig del rellotge.")
            }
            return
        }
        guard let updated=WakePlan(text) else{failed("Horaris incorrectes. Es conserva l’última sincronització.");return}
        if firstPair{data.peer=enroll;data.token=requested}
        if busy{notice="Sincronitzat amb la Mica"}
        requested="";enroll=nil;approvalTimeout?.cancel()
        online=true;busy=false
        if let pending=data.pending,abs(pending.time-clock())>75{data.pending=nil;data.until=0}
        for i in 0..<8 where data.later[i]>0{
            if updated.at[i]==data.later[i] || (updated.at[i] != 0 && updated.at[i] != data.done[i])
               || data.later[i]<=clock()-60 {data.later[i]=0}
        }
        plan=updated;data.raw=text
        refresh()
        if let pending=data.pending,updated.at[pending.slot]==pending.time{reconcile()}
    }
}

private final class WakeNotice:NSObject,UNUserNotificationCenterDelegate {
    static let shared=WakeNotice()
    static let group="mica.wake"
    static let prefix="mica.wake."
    func userNotificationCenter(_ center:UNUserNotificationCenter,willPresent n:UNNotification,
                               withCompletionHandler callback:@escaping (UNNotificationPresentationOptions)->Void){
        callback(n.request.content.sound == nil ? [.banner,.list]:[.banner,.list,.sound])
    }
    func userNotificationCenter(_ center:UNUserNotificationCenter,didReceive response:UNNotificationResponse,
                                withCompletionHandler callback:@escaping ()->Void){
        let key=response.notification.request.identifier
        let action=response.actionIdentifier
        guard key.hasPrefix(Self.prefix),["stop","later",UNNotificationDismissActionIdentifier].contains(action) else{callback();return}
        let value=String(key.dropFirst(Self.prefix.count))
        Task { @MainActor in
            await WakeSync.handle(value,later:action=="later")
            callback()
        }
    }
}

@MainActor private enum WakeOutput {
    static func configureNotifications() {
        let center=UNUserNotificationCenter.current()
        center.delegate=WakeNotice.shared
        let stop=UNNotificationAction(identifier:"stop",title:"Atura")
        let delay=UNNotificationAction(identifier:"later",title:"+ 5 min")
        let category=UNNotificationCategory(identifier:WakeNotice.group,actions:[stop,delay],
            intentIdentifiers:[],options:.customDismissAction)
        center.setNotificationCategories([category])
    }
    static func permission(_ mode:WakeMode)async throws->Bool{
        if mode == .watch{return true}
        if mode == .alarm{
            #if canImport(AlarmKit) && os(iOS) && (!targetEnvironment(macCatalyst) || MICA_CHECK_ALARMKIT)
            if #available(iOS 26,*) {
                return try await AlarmManager.shared.requestAuthorization() == .authorized
            }
            #endif
            return false
        }
        configureNotifications()
        return try await UNUserNotificationCenter.current().requestAuthorization(options:mode == .sound ? [.alert,.sound]:[.alert])
    }
    static func replace(_ events:[WakeEvent],mode:WakeMode)async throws{
        let center=UNUserNotificationCenter.current()
        let notices=mode == .sound || mode == .visual ? events:[]
        let wanted=Set(notices.map{WakeNotice.prefix+$0.id})
        let pending=await center.pendingNotificationRequests()
        let delivered=await center.deliveredNotifications()
        guard !Task.isCancelled else{return}
        let removed=pending.map(\.identifier).filter{$0.hasPrefix(WakeNotice.prefix) && !wanted.contains($0)}
        let old=delivered.map{$0.request.identifier}.filter{$0.hasPrefix(WakeNotice.prefix) && !wanted.contains($0)}
        if !removed.isEmpty{center.removePendingNotificationRequests(withIdentifiers:removed)}
        if !old.isEmpty{center.removeDeliveredNotifications(withIdentifiers:old)}
        #if canImport(AlarmKit) && os(iOS) && (!targetEnvironment(macCatalyst) || MICA_CHECK_ALARMKIT)
        if #available(iOS 26,*){try await MicaAlarm.replace(mode == .alarm ? events:[])}
        #endif
        if mode == .sound || mode == .visual {
            let settings=await center.notificationSettings()
            guard settings.authorizationStatus == .authorized else{throw WakeError.permission}
        }
        for event in notices where event.date>Date(){
            if Task.isCancelled{return}
            let id=WakeNotice.prefix+event.id
            if pending.contains(where:{$0.identifier==id && ($0.content.sound != nil)==(mode == .sound)}){continue}
            let content=UNMutableNotificationContent()
            content.title="Alarma de la Mica";content.body="Atura-la o ajorna-la cinc minuts."
            content.categoryIdentifier=WakeNotice.group
            if mode == .sound{content.sound = .default}
            var calendar=Calendar(identifier:.gregorian)
            calendar.timeZone=TimeZone(secondsFromGMT:0)!
            let components=calendar.dateComponents([.timeZone,.year,.month,.day,.hour,.minute,.second],from:event.date)
            let trigger=UNCalendarNotificationTrigger(dateMatching:components,repeats:false)
            try await center.add(UNNotificationRequest(identifier:id,content:content,trigger:trigger))
        }
    }
    enum WakeError:Error {case permission}
}

#if canImport(AlarmKit) && os(iOS) && (!targetEnvironment(macCatalyst) || MICA_CHECK_ALARMKIT)
@available(iOS 26,*)
@available(macCatalyst, unavailable)
private struct MicaAlarmInfo:AlarmMetadata{let event:String}

@available(iOS 26,*)
struct MicaWakeStop:LiveActivityIntent {
    static var title:LocalizedStringResource{"Atura l’alarma de la Mica"}
    static var isDiscoverable:Bool{false}
    @Parameter(title:"Alarma") var key:String
    init(){}
    init(_ event:WakeEvent){self.key=event.id}
    func perform()async throws->some IntentResult{
        await WakeSync.handle(key,later:false)
        return .result()
    }
}
@available(iOS 26,*)
struct MicaWakeLater:LiveActivityIntent {
    static var title:LocalizedStringResource{"Ajorna l’alarma cinc minuts"}
    static var isDiscoverable:Bool{false}
    @Parameter(title:"Alarma") var key:String
    init(){}
    init(_ event:WakeEvent){self.key=event.id}
    func perform()async throws->some IntentResult{
        await WakeSync.handle(key,later:true)
        return .result()
    }
}
@available(iOS 26,*)
@available(macCatalyst, unavailable)
@MainActor private enum MicaAlarm {
    // Namespace IDs so that no other future Pocket alarms are touched.
    static func id(_ event:WakeEvent)->UUID{
        let raw=SHA256.hash(data:Data(event.id.utf8)).map{String(format:"%02x",$0)}.joined()
        return UUID(uuidString:"57A11A40-0101-4B01-9\(raw.prefix(3))-\(raw.suffix(12))")!
    }
    static func replace(_ events:[WakeEvent])async throws{
        let manager=AlarmManager.shared
        guard manager.authorizationState == .authorized else {
            if !events.isEmpty{throw WakeOutput.WakeError.permission}
            return
        }
        let current=try manager.alarms.filter{$0.id.uuidString.hasPrefix("57A11A40-0101-4B01-9")}
        let wanted=Set(events.map{id($0)})
        for alarm in current where !wanted.contains(alarm.id){
            if alarm.state == .alerting{try manager.stop(id:alarm.id)}
            else{try manager.cancel(id:alarm.id)}
        }
        let later=AlarmButton(text:"+ 5 min",textColor:.white,systemImageName:"clock.arrow.circlepath")
        let alert:AlarmPresentation.Alert
        if #available(iOS 26.1,*) {
            alert=AlarmPresentation.Alert(title:"Alarma de la Mica",secondaryButton:later,secondaryButtonBehavior:.custom)
        } else {
            let stop=AlarmButton(text:"Atura",textColor:.white,systemImageName:"stop.circle")
            alert=AlarmPresentation.Alert(title:"Alarma de la Mica",stopButton:stop,secondaryButton:later,secondaryButtonBehavior:.custom)
        }
        for event in events where event.date>Date() {
            if Task.isCancelled{return}
            let uid=id(event)
            if current.contains(where:{$0.id==uid}){continue}
            let attributes=AlarmAttributes(presentation:AlarmPresentation(alert:alert),metadata:MicaAlarmInfo(event:event.id),tintColor:.mint)
            let config=AlarmManager.AlarmConfiguration.alarm(schedule:.fixed(event.date),attributes:attributes,
              stopIntent:MicaWakeStop(event),secondaryIntent:MicaWakeLater(event),sound:.default)
            _=try await manager.schedule(id:uid,configuration:config)
        }
    }
}
#endif
