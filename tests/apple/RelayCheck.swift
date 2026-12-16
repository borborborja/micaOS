import Foundation

@main enum RelayCheck {
    static func main() async{
        do {try await check()}
        catch {print("Apple contact failed",error.localizedDescription);exit(1)}
    }
    static func check() async throws{
        let dir=URL(fileURLWithPath:CommandLine.arguments[1])
        let load={ (file:String) in try Data(contentsOf:dir.appendingPathComponent(file)) }
        let wrong=try PocketRelay.Invitation(load("wrong.json"))
        do{_=try await wrong.redeem();fatalError("Accepted wrong trust anchor")}
        catch is URLError{}
        let grant=try PocketRelay.Invitation(load("invitation.json"))
        let key=try await grant.redeem()
        let saved=try JSONEncoder().encode(grant.relay)
        let state=String(decoding:saved,as:UTF8.self)
        precondition(!state.contains(grant.invite) && !state.contains(key))
        let peer=try JSONDecoder().decode(PocketRelay.self,from:saved)
        precondition(grant.relay==peer)
        do{_=try await grant.redeem();fatalError("Reused invitation")}
        catch let err as RelayFailure{precondition(err.message.hasPrefix("Accés revocat"))}
        if peer.engine=="talk" {
            let pcm=try load("spoken.pcm")
            for spoken in [false,true] {
                let reply=try await peer.talk(pcm,lang:"ca",token:key,spoken:spoken)
                precondition(reply.question=="Bon dia!" && reply.answer=="Hola, Mica!" && !reply.clipped)
                precondition(reply.sound==(spoken ? [Int16](repeating:289,count:1280) : []))
            }
            do { _=try await peer.ask("hello",language:"ca",history:[],voice:false,token:key);fatalError("Talk accepted text") }
            catch is RelayFailure {}
            print("Apple · TLS, Realtime transcript and exact original 16 kHz provider audio OK")
            return
        }
        let heard=try await peer.dictate(load("spoken.pcm"),lang:"ca",token:key)
        precondition(heard.lowercased().contains("bateria"),heard)
        let answer=try await peer.ask("Quant fan dos més dos? Respon amb el nombre en català.",language:"ca",
                                     history:[["Hola","Bon dia."]],voice:true,token:key)
        precondition(answer.lowercased().range(of:#"\b(?:4|quatre)\b"#,options:.regularExpression) != nil,answer)
        print("Apple · TLS and dictation ·",heard,"→",answer)
    }
}
