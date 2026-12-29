import Combine
import CoreBluetooth
import Foundation

struct AlertChoices:Codable,Equatable {
    var enabled=false
    var authorized:UUID?
    func allows(_ peer:UUID?)->Bool { enabled && peer != nil && authorized==peer }
    mutating func allow(_ peer:UUID?) {
        authorized=peer;enabled=peer != nil
    }
    var preview=false
    var calls=false
    var apps:Set<String>=[]
    static func valid(_ identifier:String)->Bool {
        let bytes=identifier.utf8
        return bytes.count<100 && bytes.contains(46) && bytes.allSatisfy {
            (65...90).contains($0) || (97...122).contains($0) || (48...57).contains($0) || $0==45 || $0==46
        }
    }
    func commands(for peer:UUID?)->[String] {
        guard allows(peer) else {return ["Y-"]}
        var values=["Y0"]
        values+=apps.filter(Self.valid).sorted().prefix(16).map {"Y+"+$0}
        values.append("Y\(1+(preview ? 2:0)+(calls ? 4:0))")
        return values
    }
    static func load()->Self {
        guard let data=UserDefaults.standard.data(forKey:"alertChoices"),
              let item=try? JSONDecoder().decode(Self.self,from:data) else {return Self()}
        return item
    }
}
@MainActor protocol StudioEndpoint:AnyObject {
    func connection(_ peer:UUID?)
    func receive(_ line:String)
}
@MainActor protocol StudioChannel:AnyObject {
    var peer:UUID? {get}
    var studio:(any StudioEndpoint)? {get set}
    func studioWrite(_ bytes:Data,completion:@escaping (Bool)->Void)
    func studioCancel(_ transaction:String)
    func studioUpdated()
}

@MainActor final class WatchLink:NSObject,ObservableObject,AgendaLink,WakeChannel,StudioChannel,@preconcurrency CBCentralManagerDelegate,@preconcurrency CBPeripheralDelegate {
    private static let service=CBUUID(string:"818FC000-7191-4918-B703-491A2A690100")
    private static let writeID=CBUUID(string:"818FC000-7191-4918-B703-491A2A690101")
    private static let notifyID=CBUUID(string:"818FC000-7191-4918-B703-491A2A690102")
    struct Seen:Identifiable {
        let id:UUID,device:CBPeripheral,rssi:Int
    }
    @Published private(set) var peers:[Seen]=[]
    @Published private(set) var scanning=false
    @Published var automaticReconnect=false
    @Published private(set) var connected=false
    @Published private(set) var connecting=false
    @Published private(set) var state="Sense connexió"
    @Published private(set) var notes:[RemoteNote]=[]
    @Published private(set) var received=0
    @Published private(set) var importing:RemoteNote?
    @Published private(set) var listening=false
    @Published private(set) var appearance:Appearance?
    @Published private(set) var styleStatus=""
    @Published private(set) var confirming=false
    private var submitted:String?
    private var styleDeadline:Task<Void,Never>?
    func style(_ choice:Appearance?=nil) {
        let message=choice?.packet ?? "H?"
        guard connected,!confirming,outgoing.count<48,limit>=30 else {
            styleStatus="Comprova la connexió i torna-hi."
            return
        }
        guard choice==nil || choice?.packet != nil else {styleStatus="Revisa el nom.";return}
        submitted=choice?.packet;confirming=true
        styleStatus=choice==nil ? "Consultant la Mica…" : "Esperant la resposta del rellotge…"
        enqueue(message)
        styleDeadline=Task { [weak self] in
            try? await Task.sleep(nanoseconds:8_000_000_000)
            guard !Task.isCancelled,let self,self.confirming else {return}
            self.styleStatus="Sense confirmació. Desbloqueja la Mica i torna-hi."
            self.submitted=nil;self.confirming=false
        }
    }
    @Published var alerts=AlertChoices.load()
    @Published private(set) var known:Set<String>=["com.apple.MobileSMS","com.apple.mobilephone","com.apple.mobilemail"]
    @Published private(set) var alertStatus=""
    func updateAlerts() {
        let settings=alerts
        UserDefaults.standard.set(try? JSONEncoder().encode(settings),forKey:"alertChoices")
        syncAlerts()
    }
    private var retryAlerts=false
    private func syncAlerts() {
        retryAlerts=false
        guard connected else {alertStatus=alerts.enabled ? "Connecta la Mica autoritzada." : "Notificacions desactivades.";return}
        let commands=alerts.commands(for:peer)
        // Retire old requests before replacing the allowlist. Revoke first,
        // even with pending audio, an unfinished sync or a locked display.
        outgoing.removeAll{$0.first==89}
        let allowed=alerts.allows(peer)
        if allowed && (limit<102 || outgoing.count+commands.count>48) {
            outgoing.insert(Data("Y-".utf8),at:0);next()
            alertStatus="S’han aturat les notificacions. Reconnecta la Mica i torna-hi."
            return
        }
        outgoing.insert(contentsOf:commands.map{Data($0.utf8)},at:0);next()
        alertStatus=allowed ? "Permet compartir les notificacions del sistema amb la Mica." :
            alerts.enabled ? "Notificacions autoritzades en un altre rellotge." : "Notificacions desactivades."
    }
    private(set) var watchSilent=false
    var startInput:((String)->Void)?
    var incoming:(([Int16])->Void)?
    var voice:(([Int16],String)->Void)?
    var stop:(()->Void)?
    var decision:((String)->Void)?
    var acceptedNote:((RemoteNote,Transfer,String)throws->Void)?
    var directory:URL?
    private var manager:CBCentralManager?
    private var device:CBPeripheral?
    private var channel:CBCharacteristic?
    private var timeout:Task<Void,Never>?
    private var transfer:Transfer?
    private var stream:[Int16]?
    private var codec=VoiceWire()
    private var language="ca"
    weak var studio:(any StudioEndpoint)?
    private var pendingStudio:Data?
    private var studioAck:((Bool)->Void)?
    func studioWrite(_ bytes:Data,completion:@escaping (Bool)->Void) {
        guard connected,channel != nil,limit>=174,bytes.first==64,(10...172).contains(bytes.count),
              outgoing.count<48,pendingStudio==nil,!listening,importing==nil
        else {completion(false);return}
        pendingStudio=bytes;studioAck=completion
        outgoing.append(bytes);next()
    }
    private func finishStudio(_ success:Bool) {
        let reply=studioAck
        pendingStudio=nil;studioAck=nil;reply?(success)
    }
    func studioCancel(_ transaction:String) {
        outgoing.removeAll{$0.first==64}
        finishStudio(false)
        if connected,transaction.utf8.count==8,UInt32(transaction,radix:16) != nil {enqueue("@X"+transaction)}
    }
    func studioUpdated() { if connected {style()} }
    private var outgoing:[Data]=[],calendarFrames:[Data]=[]
    private(set) var extendedCalendar=false
    private var inFlight=false
    private var sent:Data?
    private var waitedForAuth=false
    private var deadline:Date?
    private var watchdog:Task<Void,Never>?
    private var weatherTask:Task<Void,Never>?
    @Published private(set) var weatherAllowed=false
    @Published private(set) var weatherStatus=""
    func scan() {
        disconnect()
        scanning=true
        peers.removeAll()
        state="Cercant rellotges…"
        if manager==nil { manager=CBCentralManager(delegate:self,queue:.main) }
        else if let manager { centralManagerDidUpdateState(manager) }
    }
    private func arm(_ seconds:UInt64) {
        timeout?.cancel()
        timeout=Task { [weak self] in
            try? await Task.sleep(nanoseconds:seconds*1_000_000_000)
            guard !Task.isCancelled,let self,!self.connected else { return }
            if self.scanning && !self.peers.isEmpty {
                self.manager?.stopScan();self.scanning=false;self.state="Tria el teu rellotge."
            } else { self.disconnect("Sense resposta. Obre Bluetooth a la Mica i torna-hi.") }
        }
    }
    func centralManagerDidUpdateState(_ central:CBCentralManager) {
        guard central.state == .poweredOn else {
            if central.state != .unknown && central.state != .resetting {
                disconnect(central.state == .unauthorized ? "Permet el Bluetooth als ajustos del sistema." : "Activa el Bluetooth.")
            }
            return
        }
        if scanning { central.scanForPeripherals(withServices:[Self.service]); arm(22) }
    }
    func centralManager(_ central:CBCentralManager,didDiscover peripheral:CBPeripheral,
                        advertisementData:[String:Any],rssi RSSI:NSNumber) {
        guard scanning,!peers.contains(where:{$0.id==peripheral.identifier}) else { return }
        peers.append(Seen(id:peripheral.identifier,device:peripheral,rssi:RSSI.intValue))
    }
    func connect(_ seen:Seen) {
        guard manager?.state == .poweredOn, !connected,!connecting else {return}
        manager?.stopScan()
        scanning=false
        peers.removeAll()
        device=seen.device;device?.delegate=self
        connecting=true
        state="Confirma el PIN que mostra la pantalla de la Mica."
        manager?.connect(seen.device,options:[CBConnectPeripheralOptionEnableAutoReconnect:automaticReconnect])
        arm(65)
    }
    func disconnect(_ reason:String="Sense connexió") {
        endSession(reason,waiting:false)
    }
    private func endSession(_ reason:String,waiting:Bool) {
        timeout?.cancel();timeout=nil
        watchdog?.cancel();watchdog=nil
        weatherTask?.cancel();weatherTask=nil;weatherAllowed=false;weatherStatus=""
        manager?.stopScan()
        if !waiting,let device { device.delegate=nil;manager?.cancelPeripheralConnection(device) }
        connected=false;connecting=waiting;scanning=false;extendedCalendar=false
        finishStudio(false);studio?.connection(nil)
        wake.disconnect();schedule?.disconnect();sent=nil;cancelReading()
        styleDeadline?.cancel();styleStatus="";appearance=nil;submitted=nil;confirming=false
        alertStatus="";retryAlerts=false
        if !waiting {device=nil}
        channel=nil;peers.removeAll();notes.removeAll()
        stream=nil;listening=false;outgoing.removeAll();inFlight=false;waitedForAuth=false
        transfer=nil;importing=nil;received=0
        stop?()
        state=reason
    }
    func centralManager(_ central:CBCentralManager,didFailToConnect peripheral:CBPeripheral,error:Error?) {
        guard peripheral===device else {return}
        disconnect("No s’ha pogut vincular el rellotge.")
    }
    func centralManager(_ central:CBCentralManager,didDisconnectPeripheral peripheral:CBPeripheral,error:Error?) {
        if peripheral===device {disconnect("Connexió tancada.")}
    }
    func centralManager(_ central:CBCentralManager,didDisconnectPeripheral peripheral:CBPeripheral,
                        timestamp:CFAbsoluteTime,isReconnecting:Bool,error:Error?) {
        guard peripheral===device else {return}
        if isReconnecting && automaticReconnect && connected {
            endSession("Enllaç interromput. Tornant a connectar la Mica…",waiting:true)
            arm(145)
        } else {disconnect("Connexió tancada.")}
    }
    func centralManager(_ central:CBCentralManager,didConnect peripheral:CBPeripheral) {
        guard peripheral===device else {central.cancelPeripheralConnection(peripheral);return}
        guard connecting else {return}
        arm(65)
        peripheral.discoverServices([Self.service])
    }
    func peripheral(_ p:CBPeripheral,didDiscoverServices error:Error?) {
        guard p===device else {return}
        guard error==nil,let service=p.services?.first(where:{$0.uuid==Self.service})
        else {disconnect("El dispositiu no té el servei micaOS.");return}
        p.discoverCharacteristics([Self.writeID,Self.notifyID],for:service)
    }
    func peripheral(_ p:CBPeripheral,didDiscoverCharacteristicsFor service:CBService,error:Error?) {
        guard p===device else {return}
        guard error==nil,let chars=service.characteristics,let rx=chars.first(where:{$0.uuid==Self.writeID}),
              let tx=chars.first(where:{$0.uuid==Self.notifyID}) else {
            disconnect("Versió incompatible de micaOS.");return
        }
        channel=rx
        p.setNotifyValue(true,for:tx)
    }
    func peripheral(_ p:CBPeripheral,didUpdateNotificationStateFor c:CBCharacteristic,error:Error?) {
        guard p===device else {return}
        guard error==nil,c.isNotifying else { disconnect("No s’ha pogut obrir el canal de veu.");return }
        // The encrypted write has to succeed before the UI says connected.
        waitedForAuth=true
        enqueue("T\(Int(Date().timeIntervalSince1970))")
    }
    private var limit:Int {
        min(244,device?.maximumWriteValueLength(for:.withoutResponse) ?? 0)
    }
    func enqueue(_ text:String) {
        guard channel != nil, connected || waitedForAuth, outgoing.count<48 else { return }
        outgoing.append(Data(text.clipped(max(1,limit)).utf8))
        next()
    }
    func reply(_ text:String) {
        if limit>=158 { for part in VoiceWire.answer(text){enqueue(part)} }
        enqueue("A"+text)
    }
    func preview(_ raw:String) {
        guard listening,connected else {return}
        outgoing.removeAll { $0.first==81 }
        enqueue("Q"+raw)
    }
    private func next() {
        guard !inFlight,!outgoing.isEmpty || !calendarFrames.isEmpty,let device,let channel else {return}
        inFlight=true
        let frame=outgoing.isEmpty ? calendarFrames.removeFirst():outgoing.removeFirst();sent=frame
        device.writeValue(frame,for:channel,type:.withResponse)
    }
    func peripheral(_ p:CBPeripheral,didWriteValueFor characteristic:CBCharacteristic,error:Error?) {
        guard p===device else {return}
        inFlight=false
        let frame=sent;sent=nil
        if let frame,frame.first==85 {
            if error != nil {wake.failed("Comprova la versió i el bloqueig del rellotge.")}
            next();return
        }
        if let frame,frame.first==64 {
            if frame==pendingStudio {finishStudio(error==nil)}
            next();return
        }
        if let _=error {
            if waitedForAuth {disconnect("Desbloqueja la Mica i comprova l’enllaç Bluetooth.");return}
            if let frame,frame.first==89 {
                guard frame != Data("Y-".utf8),frame != Data("Y0".utf8) else {
                    disconnect("S’han retirat les notificacions i s’ha tancat l’enllaç.");return
                }
                outgoing.removeAll{$0.first==89}
                retryAlerts=alerts.allows(peer)
                alertStatus="Desbloqueja la Mica per aplicar les notificacions."
                next();return
            }
            if let frame,Self.calendarFrame(frame){finishCalendar(false);next();return}
            finishCalendar(false)
            state="Petició rebutjada. Comprova el bloqueig i el permís de notes."
            transfer=nil;importing=nil
            outgoing.removeAll{$0.first != 89 && $0 != Data([67])};finishStudio(false)
            next();return
        }
        if waitedForAuth {
            waitedForAuth=false
            timeout?.cancel();timeout=nil
            connected=true;connecting=false
            if limit>=30 {style()}
            state=limit<174 ? "Enllaç limitat. No hi ha prou espai per a la veu o les notes." : "Enllaç actiu · hora sincronitzada"
            #if os(iOS)
            if alerts.enabled { syncAlerts() }
            #endif
            schedule?.connect()
            wake.connect()
            studio?.connection(peer)
        } else if let frame,frame==finalCommand {finishCalendar(true)}
        next()
    }
    func sendAudio(_ samples:[Int16],text:String) async throws {
        guard let device,let channel,limit>=165 else { throw PocketError("El canal Bluetooth és massa petit per a la veu.") }
        var encoder=VoiceWire()
        var pages=VoiceWire.pages(text,samples:samples.count)
        if pages.count<=1 {pages=[]}
        for start in stride(from:0,to:samples.count,by:320) {
            if let page=pages.first, start>=page.offset {
                enqueue("A"+page.text)
                pages.removeFirst()
            }
            let beginning=ContinuousClock.now
            while !device.canSendWriteWithoutResponse || inFlight {
                try Task.checkCancellation()
                guard beginning.duration(to:.now)<Duration.seconds(3) else { throw PocketError("El canal de veu no respon.") }
                try await Task.sleep(nanoseconds:4_000_000)
            }
            try Task.checkCancellation()
            guard connected,self.device===device else {throw CancellationError()}
            let end=min(start+320,samples.count)
            device.writeValue(encoder.send(samples[start..<end]),for:channel,type:.withoutResponse)
            let elapsed=beginning.duration(to:.now)
            if elapsed < .milliseconds(20) { try await Task.sleep(for:.milliseconds(20)-elapsed) }
        }
    }
    func permitWeather(_ yes:Bool) {
        guard connected else {return}
        weatherTask?.cancel()
        weatherAllowed=yes
        weatherStatus=yes ? "Demanant el municipi…" : "Previsió desactivada."
        enqueue(yes ? "W+":"W-")
    }
    private func forecast(_ query:String) {
        if query=="?" {weatherStatus="Activa la previsió del temps per a aquesta connexió.";return}
        if query=="-" {weatherAllowed=false;weatherStatus="Configura primer el municipi a la Mica.";return}
        guard weatherAllowed else {return}
        weatherTask?.cancel()
        weatherTask=Task { [weak self] in
            do {
                let wire=try await HourlyWeather.fetch(query)
                guard !Task.isCancelled,let self,self.connected,self.weatherAllowed else {return}
                self.enqueue(wire);self.weatherStatus="Previsió d’Open-Meteo a la cua d’enviament."
            } catch {
                if !Task.isCancelled {self?.enqueue("W!");self?.weatherStatus="Sense previsió. Revisa la connexió."}
            }
        }
    }
    private var reading:LocalAction?
    private var result:CheckedContinuation<String?,Never>?
    private var readDeadline:Task<Void,Never>?
    func cancelReading(_ value:String?=nil) {
        readDeadline?.cancel();readDeadline=nil;reading=nil
        outgoing.removeAll{$0.first==75}
        let callback=result;result=nil
        callback?.resume(returning:value)
    }
    func readFact(_ action:LocalAction) async->String? {
        guard connected,action.fact,outgoing.count<48,limit>=159 else {return nil}
        cancelReading()
        return await withCheckedContinuation { callback in
            reading=action;result=callback
            enqueue(action.query)
            readDeadline=Task { [weak self] in
                try? await Task.sleep(for:.milliseconds(3500))
                if !Task.isCancelled && self?.reading?.id==action.id {self?.cancelReading()}
            }
        }
    }
    var peer:UUID? { connected ? device?.identifier:nil }
    lazy var wake=WakeSync(self)
    @discardableResult func sendWake(_ message:String)->Bool{
        guard connected,channel != nil,limit>=174,message.utf8.count<=40,
              message.first=="U",outgoing.count<54 else{return false}
        if message.hasPrefix("U-"){outgoing.removeAll{$0.first==85}}
        outgoing.insert(Data(message.utf8),at:0)
        next()
        return true
    }
    weak var schedule:AgendaSync?
    private var calendarDeadline:Task<Void,Never>?
    private var confirmCalendar:((Bool)->Void)?
    private var finalCommand:Data?
    private static func calendarFrame(_ packet:Data)->Bool {
        packet.count>1 && (packet.first==67 || (packet.first==69 && packet.dropFirst().first==43))
    }
    func flushCalendar(clear:Bool) {
        calendarDeadline?.cancel()
        confirmCalendar=nil;finalCommand=nil
        calendarFrames.removeAll()
        if clear && connected {outgoing.insert(Data([67]),at:0);next()}
    }
    private func finishCalendar(_ success:Bool) {
        let reply=confirmCalendar
        flushCalendar(clear:false)
        reply?(success)
    }
    func sendCalendar(_ batch:[String],confirm:@escaping (Bool)->Void) {
        flushCalendar(clear:false)
        let packets=batch.map{Data($0.utf8)}
        guard connected,channel != nil,limit>=172,(2...(extendedCalendar ? 98:12)).contains(batch.count),
              outgoing.count<48,packets.allSatisfy({Self.calendarFrame($0)&&$0.count<=limit})
              else {confirm(false);return}
        finalCommand=packets.last
        confirmCalendar=confirm
        calendarFrames=packets
        calendarDeadline=Task { [weak self] in
            try? await Task.sleep(for:.seconds(batch.count>12 ? 55:20))
            if !Task.isCancelled {self?.finishCalendar(false)}
        }
        next()
    }
    func list() {
        guard importing==nil else {return}
        notes.removeAll();state="Consultant les notes…";enqueue("L")
    }
    func download(_ note:RemoteNote) {
        guard importing==nil else {return}
        importing=note;received=0;transfer=nil
        state="Demanant la nota…";enqueue("G\(note.id)")
        deadline=Date().addingTimeInterval(12)
        watchdog?.cancel()
        watchdog=Task { [weak self] in
            while !Task.isCancelled {
                try? await Task.sleep(nanoseconds:1_000_000_000)
                guard !Task.isCancelled,let self,self.importing != nil,let deadline=self.deadline else { return }
                if deadline < Date() {
                    self.transfer=nil;self.importing=nil;self.state="Transferència interrompuda."
                    return
                }
            }
        }
    }
    func peripheral(_ p:CBPeripheral,didUpdateValueFor c:CBCharacteristic,error:Error?) {
        guard p===device,connected,c.uuid==Self.notifyID else {return}
        guard error==nil,let payload=c.value else { disconnect("S’ha interromput la comunicació.");return }
        process(payload)
    }
    func receiveAlert(_ text:String,from peer:UUID?) {
        guard alerts.allows(peer) else {return}
        switch text {
        case "=":alertStatus="Notificacions actives per a les aplicacions triades."
        case "!":alertStatus="Revisa el permís per compartir notificacions als ajustos de Bluetooth de l’iPhone."
        case "?":alertStatus="L’acció de la trucada no està disponible."
        default:
            let identifier=String(text.dropFirst())
            if text.hasPrefix("+"),known.count<128,AlertChoices.valid(identifier) {known.insert(identifier)}
        }
    }
    func process(_ data:Data) {
        guard let kind=data.first,data.count<=247 else {return}
        let type=UnicodeScalar(kind)
        lazy var text=String(decoding:data.dropFirst(),as:UTF8.self)
        do {
            switch type {
            case "@":if data.count<=143 {studio?.receive("@"+text)}
            case "U":wake.packet(text)
            case "K":if let answer=reading?.reading(text) {cancelReading(answer)}
            case "C":
                if text==":96" && !extendedCalendar {
                    extendedCalendar=true;schedule?.unlocked()
                }else if text=="?" {
                    if retryAlerts {syncAlerts()}
                    schedule?.unlocked()
                }
            case "H":
                guard let peer=Appearance.parse("H"+text) else {return}
                styleDeadline?.cancel()
                styleStatus=submitted==nil ? "" : submitted==peer.packet ? "Canvis aplicats al rellotge." : "El rellotge ha retornat uns altres ajustos."
                appearance=peer;submitted=nil;confirming=false
            case "Y":receiveAlert(text,from:peer)
            case "B":
                stop?()
                // Keep any permission changes in order while a voice turn starts.
                outgoing.removeAll { $0.first != 89 && $0.first != 72 && $0.first != 67 && $0.first != 85 && !Self.calendarFrame($0) }
                if pendingStudio != sent {finishStudio(false)}
                listening=true;stream=[];codec=VoiceWire()
                let code=String(text.prefix(2))
                guard (text==code || text==code+"T"),Sound.languages[code] != nil else {
                    stream=nil;listening=false;state="Idioma del rellotge incorrecte.";return
                }
                language=code;watchSilent=text==code+"T"
                state="Escoltant…"
                startInput?(language)
            case "V":
                guard stream != nil else { return }
                try codec.receive(data,samples:&stream!)
                if let stream { incoming?(Array(stream.suffix(320))) }
            case "F":
                outgoing.removeAll { $0.first==81 }
                defer { stream=nil; listening=false }
                guard let input=stream,input.count>=1600 else {
                    stop?();enqueue("AÀudio massa curt o incomplet");enqueue("D");state="Repeteix la pregunta.";return
                }
                state="Pregunta rebuda";voice?(input,language)
            case "W":forecast(text)
            case "J":decision?(text)
            case "I":
                listening=false;stream=nil;stop?();state="Conversa aturada"
            case "L":
                if text=="." { state="\(notes.count) notes al rellotge" }
                else if let note=RemoteNote(text),notes.count<99 {notes.append(note)}
            case "G":
                if importing != nil,let directory {transfer=try Transfer(text,directory:directory);state="Transferint la nota…"}
            case "M","O":
                guard let transfer else {return}
                try transfer.append(data)
                if transfer.length-received>8192 { received=transfer.length; deadline=Date().addingTimeInterval(12) }
            case "Z":
                guard let transfer,let importing,let acceptedNote else {return}
                try acceptedNote(importing,transfer,text)
                self.transfer=nil;self.importing=nil
                state="Nota verificada"
            case "X":
                if text=="voice" {stream=nil;listening=false;stop?();state="Error de veu al rellotge."}
                else {throw PocketError("No s’ha pogut transferir la nota.")}
            default: break
            }
        } catch {
            if kind==86 { stream=nil;listening=false;stop?() }
            else { transfer=nil;importing=nil }
            state=error.localizedDescription
        }
    }
}

// Weather uses the place the user set on the watch. No phone GPS or model.
struct HourlyWeather:Decodable {
    struct DataPoints:Decodable {
        let time:[Int],temperature_2m:[Double],weather_code:[Int]
    }
    let hourly:DataPoints
    func wire(_ key:Int,now:Int) throws ->String {
        let h=hourly
        guard h.time.count==4,h.temperature_2m.count==4,h.weather_code.count==4,
              (now-3700...now+90).contains(h.time[0]) else {throw PocketError("Previsió caducada.")}
        var values=[key,h.time[0]]
        for i in 0..<4 {
            guard h.time[i]==h.time[0]+i*3600, (-100...80).contains(h.temperature_2m[i]),
                  (0...99).contains(h.weather_code[i]) else {throw PocketError("Previsió incompleta.")}
            values += [Int(h.temperature_2m[i].rounded()),h.weather_code[i]]
        }
        return "W"+values.map(String.init).joined(separator:",")
    }
    static func fetch(_ query:String) async throws ->String {
        let fields=query.components(separatedBy:",")
        guard fields.count==3 else {throw PocketError("Revisa el municipi al rellotge.")}
        let v=fields.compactMap(Int.init)
        guard v.count==3, (1...2147483647).contains(v[0]), (-900000...900000).contains(v[1]),
              (-1800000...1800000).contains(v[2]) else {throw PocketError("Revisa el municipi al rellotge.")}
        let url="https://api.open-meteo.com/v1/forecast?latitude=\(Double(v[1])/10000)&longitude=\(Double(v[2])/10000)&hourly=temperature_2m,weather_code&forecast_hours=4&timeformat=unixtime"
        let config=URLSessionConfiguration.ephemeral
        config.timeoutIntervalForRequest=10
        config.timeoutIntervalForResource=15
        config.httpCookieStorage=nil
        let session=URLSession(configuration:config,delegate:NoRedirect(),delegateQueue:nil)
        defer {session.invalidateAndCancel()}
        let (stream,response)=try await session.bytes(from:URL(string:url)!)
        let status=(response as? HTTPURLResponse)?.statusCode ?? 0
        guard status==200 else {throw PocketError("Sense previsió (HTTP \(status)).")}
        guard response.expectedContentLength<=8192 else {throw PocketError("Previsió massa gran.")}
        var data=Data()
        for try await byte in stream {
            guard data.count<8192 else {throw PocketError("Previsió massa gran.")}
            data.append(byte)
        }
        return try JSONDecoder().decode(Self.self,from:data).wire(v[0],now:Int(Date().timeIntervalSince1970))
    }
}
