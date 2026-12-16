#if os(iOS) || os(watchOS)
import WatchConnectivity
import Combine
import Foundation

/// The only payload of the companion connection is the validated appearance
/// packet already understood by the ESP32. No microphone, notes, or sleep data.
@MainActor final class WristLink:NSObject,ObservableObject,WCSessionDelegate {
    static let shared=WristLink()
    private static let key="mica.wrist.appearance"
    @Published var style=Appearance()
    @Published private(set) var status=""
    private var pending:String?
    override init() {
        super.init()
        if let value=UserDefaults.standard.string(forKey:Self.key),let parsed=Appearance.parse(value){style=parsed}
        guard WCSession.isSupported() else {
            status="La connexió amb Apple Watch no està disponible."
            return
        }
        let session=WCSession.default
        session.delegate=self
        session.activate()
    }

    nonisolated func session(_ session:WCSession,activationDidCompleteWith state:WCSessionActivationState,error:Error?) {
        Task { @MainActor [weak self] in
            guard let self else {return}
            guard state == .activated else { self.status="No s’ha pogut activar la connexió.";return }
            #if os(watchOS)
            self.receive(WCSession.default.receivedApplicationContext["appearance"] as? String)
            #else
            self.flush()
            #endif
        }
    }

    #if os(iOS)
    func send(_ appearance:Appearance){
        guard let packet=appearance.packet,WCSession.isSupported() else {
            status="Comprova el nom i la compatibilitat de l’Apple Watch."
            return
        }
        style=appearance
        pending=packet
        status="Preparant l’enllaç…"
        flush()
    }
    private func flush(){
        guard let packet=pending else {return}
        let session=WCSession.default
        guard session.activationState == .activated else {return}
        guard session.isPaired,session.isWatchAppInstalled else {
            pending=nil
            status="Instal·la la Mica a l’Apple Watch i torna-hi."
            return
        }
        pending=nil
        do {
            try session.updateApplicationContext(["appearance":packet])
            UserDefaults.standard.set(packet,forKey:Self.key)
            status="Aparença preparada per sincronitzar. Comprova-la a l’Apple Watch."
        } catch {status="No s’ha pogut enviar l’aparença."}
    }
    nonisolated func sessionDidBecomeInactive(_ session:WCSession){
        Task { @MainActor [weak self] in
            self?.pending=nil;self?.status=""
        }
    }
    nonisolated func sessionDidDeactivate(_ session:WCSession){ session.activate() }
    #else
    private func receive(_ value:String?){
        guard let value,let next=Appearance.parse(value) else {return}
        style=next
        UserDefaults.standard.set(value,forKey:Self.key)
    }
    nonisolated func session(_ session:WCSession,didReceiveApplicationContext context:[String:Any]) {
        let value=context["appearance"] as? String
        Task { @MainActor [weak self] in self?.receive(value) }
    }
    #endif
}
#endif
