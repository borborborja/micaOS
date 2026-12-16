import CryptoKit
import Foundation
import Security

struct RelayFailure:LocalizedError {
    let message:String
    var errorDescription:String? {message}
    init(_ message:String){self.message=message}
}

private final class RelayTrust:NSObject,URLSessionTaskDelegate,@unchecked Sendable {
    let root:SecCertificate
    let address:String
    let port:Int
    init(_ root:SecCertificate,_ address:String,_ port:Int){
        self.root=root;self.address=address;self.port=port
    }
    func urlSession(_ session:URLSession,task:URLSessionTask,willPerformHTTPRedirection response:HTTPURLResponse,
                    newRequest request:URLRequest,completionHandler:@escaping @Sendable (URLRequest?)->Void) {
        completionHandler(nil)
    }
    func urlSession(_ session:URLSession,task:URLSessionTask,didReceive challenge:URLAuthenticationChallenge,
                    completionHandler:@escaping @Sendable (URLSession.AuthChallengeDisposition,URLCredential?)->Void) {
        urlSession(session,didReceive:challenge,completionHandler:completionHandler)
    }
    func urlSession(_ session:URLSession,didReceive challenge:URLAuthenticationChallenge,
                    completionHandler:@escaping @Sendable (URLSession.AuthChallengeDisposition,URLCredential?)->Void) {
        let space=challenge.protectionSpace
        guard space.authenticationMethod==NSURLAuthenticationMethodServerTrust,
              space.host==address,space.port==port,let trust=space.serverTrust,
              SecTrustSetPolicies(trust,SecPolicyCreateSSL(true,address as CFString))==errSecSuccess,
              SecTrustSetAnchorCertificates(trust,[root] as CFArray)==errSecSuccess,
              SecTrustSetAnchorCertificatesOnly(trust,true)==errSecSuccess,
              SecTrustSetNetworkFetchAllowed(trust,false)==errSecSuccess
        else {completionHandler(.cancelAuthenticationChallenge,nil);return}
        guard SecTrustEvaluateWithError(trust,nil) else {
            completionHandler(.cancelAuthenticationChallenge,nil);return
        }
        completionHandler(.useCredential,URLCredential(trust:trust))
    }
}

// Only this public configuration is Codable. The one-use invitation is
// transient, the separately issued credential is kept in Keychain.
struct PocketRelay:Codable,Equatable,Sendable {
    let format:String,host:String,port:Int,engine:String,target:String,anchor:Data
    var url:String { "https://\(host):\(port)/pocket/v1/" }
    var digest:String { SHA256.hash(data:anchor).map{String(format:"%02X",$0)}.joined() }
    var identity:String { url+engine+"|"+target+"|"+digest }
    var code:String {
        let bytes=Array(digest.prefix(16))
        return stride(from:0,to:16,by:4).map{String(bytes[$0..<($0+4)])}.joined(separator:" ")
    }
    var label:String { (engine=="talk" ? "OpenClaw Realtime" : engine=="agent" ? "OpenClaw" : engine=="local" ? "Ollama" : "Apple")+" · "+target+"\n"+host+":"+String(port) }

    struct Invitation:Identifiable,Sendable {
        let relay:PocketRelay,invite:String,expires:Int
        let id=UUID()
        init(_ data:Data)throws{
            guard data.count<=4096 else{throw RelayFailure("Tria una invitació de Mica Pont.")}
            struct Ticket:Decodable{let invite:String,expires:Int}
            let info=try JSONDecoder().decode(Ticket.self,from:data)
            relay=try JSONDecoder().decode(PocketRelay.self,from:data)
            invite=info.invite;expires=info.expires
            try relay.validate()
            guard PocketRelay.valid(invite),Double(expires)>Date().timeIntervalSince1970 else{
                throw RelayFailure("La invitació ha caducat. Crea’n una altra al pont.")
            }
        }
        func redeem() async throws -> String {
            struct Reply:Decodable{let token:String,engine:String,target:String}
            let data=try await relay.send("activate",token:invite,body:Data("{}".utf8))
            let reply=try JSONDecoder().decode(Reply.self,from:data)
            guard PocketRelay.valid(reply.token),reply.token != invite,reply.engine==relay.engine,reply.target==relay.target
            else{throw RelayFailure("No s’ha pogut verificar el perfil de Mica Pont.")}
            return reply.token
        }
    }
    private static func valid(_ key:String)->Bool {
        key.utf8.count==43 && key.utf8.allSatisfy{ (65...90).contains($0) || (97...122).contains($0) || (48...57).contains($0) || $0==45 || $0==95 }
    }
    func validate() throws {
        let ip=host.split(separator:".",omittingEmptySubsequences:false).compactMap{UInt8($0)}
        guard format=="mica-pocket-v1",ip.count==4,host==ip.map({String($0)}).joined(separator:"."),
              ip[0]==10 || ip[0]==127 || (ip[0]==172 && (16...31).contains(ip[1])) ||
              (ip[0]==192 && ip[1]==168) || (ip[0]==169 && ip[1]==254),
              (1024...65535).contains(port),["agent","apple","local","talk"].contains(engine),
              (1...160).contains(target.utf8.count),target.rangeOfCharacter(from:.controlCharacters)==nil,
              anchor.count<=1400,let cert=SecCertificateCreateWithData(nil,anchor as CFData),
              SecCertificateCopyData(cert) as Data==anchor else{throw RelayFailure("Invitació no vàlida.")}
    }
    private func send(_ path:String,token:String,body:Data,lang:String?=nil,turn:String?=nil) async throws -> Data {
        try validate()
        guard Self.valid(token),let dest=URL(string:url+path),let cert=SecCertificateCreateWithData(nil,anchor as CFData)
        else{throw RelayFailure("Vincula Mica Pont als ajustos.")}
        var request=URLRequest(url:dest)
        request.httpMethod="POST"
        request.timeoutInterval=path=="activate" ? 15:99
        request.setValue(lang==nil ? "application/json":"application/octet-stream",forHTTPHeaderField:"Content-Type")
        request.setValue("Bearer "+token,forHTTPHeaderField:"Authorization")
        if let lang{request.setValue(lang,forHTTPHeaderField:"X-Mica-Language")}
        if let turn{request.setValue(turn,forHTTPHeaderField:"X-Mica-Turn")}
        request.httpBody=body
        let settings=URLSessionConfiguration.ephemeral
        settings.httpShouldSetCookies=false;settings.urlCache=nil;settings.urlCredentialStorage=nil
        settings.timeoutIntervalForResource=request.timeoutInterval
        let trust=RelayTrust(cert,host,port)
        let client=URLSession(configuration:settings,delegate:trust,delegateQueue:nil)
        defer {client.invalidateAndCancel()}
        try Task.checkCancellation()
        let (bytes,response)=try await client.bytes(for:request,delegate:trust)
        switch (response as? HTTPURLResponse)?.statusCode {
        case 200:break
        case 401:throw RelayFailure("Accés revocat o invitació caducada. Torna a vincular el pont.")
        case 409:throw RelayFailure("El pont està ocupat o la consulta ja s’ha enviat.")
        case 403:throw RelayFailure("Revisa els permisos de Mica Pont a OpenClaw.")
        case 422:throw RelayFailure("Sense transcripció. Tria Veu o revisa OpenClaw.")
        case 429:throw RelayFailure("Massa consultes. Espera abans de tornar-hi.")
        case 503:throw RelayFailure("Realtime no disponible. Revisa el proveïdor i el model.")
        case 504:throw RelayFailure("Temps esgotat. Comprova l’acció abans de repetir.")
        default:throw RelayFailure("El pont no ha pogut completar la consulta.")
        }
        let limit=turn==nil ? 120000:1520000
        guard response.expectedContentLength<=Int64(limit) else{throw RelayFailure("La resposta és massa llarga.")}
        var result=Data()
        for try await byte in bytes{
            guard result.count<limit else{throw RelayFailure("La resposta és massa llarga.")}
            result.append(byte)
        }
        return result
    }
    struct Reply:Decodable,Sendable {
        let question:String,answer:String,audio:Data,clipped:Bool
        var sound:[Int16] {
            audio.withUnsafeBytes { bytes in
                stride(from:0,to:bytes.count,by:2).map{
                    Int16(littleEndian:bytes.loadUnaligned(fromByteOffset:$0,as:Int16.self))
                }
            }
        }
    }
    func talk(_ pcm:Data,lang:String,token:String,spoken:Bool) async throws -> Reply {
        guard engine=="talk",(3200...800000).contains(pcm.count),pcm.count%2==0,["ca","es","it","en"].contains(lang)
        else{throw RelayFailure("Revisa la durada i l’idioma de la pregunta.")}
        let turn=UUID().uuidString.lowercased().replacingOccurrences(of:"-",with:"")+(spoken ? ":voice":":text")
        let data=try await send("realtime",token:token,body:pcm,lang:lang,turn:turn)
        let result=try JSONDecoder().decode(Reply.self,from:data)
        guard (spoken || result.audio.isEmpty),result.audio.count<=1024000,result.audio.count%2==0,
              !result.audio.isEmpty || !result.answer.trimmingCharacters(in:.whitespacesAndNewlines).isEmpty,
              result.answer.unicodeScalars.count<=16000,result.question.unicodeScalars.count<=3000
        else{throw RelayFailure("No s’ha rebut una resposta vàlida de Realtime.")}
        return result
    }
    func dictate(_ pcm:Data,lang:String,token:String) async throws -> String {
        guard (3200...800000).contains(pcm.count),pcm.count%2==0,["ca","es","it","en"].contains(lang)
        else{throw RelayFailure("Revisa la durada i l’idioma de la pregunta.")}
        struct Reply:Decodable{let text:String}
        let data=try await send("dictate",token:token,body:pcm,lang:lang)
        let text=try JSONDecoder().decode(Reply.self,from:data).text.trimmingCharacters(in:.whitespacesAndNewlines)
        guard !text.isEmpty,text.utf8.count<=12000 else{throw RelayFailure("No he sentit la pregunta. Torna-hi.")}
        return text
    }
    func ask(_ text:String,language:String,history:[[String]],voice:Bool,token:String) async throws -> String {
        guard engine != "talk" else{throw RelayFailure("Aquest perfil Realtime admet preguntes de veu. Prem Parla a Xat.")}
        struct Item:Encodable {
            let text:String,lang:String,history:[[String]],voice:Bool
            let id=UUID().uuidString.lowercased().replacingOccurrences(of:"-",with:"")
        }
        struct Reply:Decodable {let answer:String}
        let pairs=history.suffix(4).filter{$0.count==2}.map{$0.map{String($0.unicodeScalars.prefix(1900))}}
        let data=try JSONEncoder().encode(Item(text:text,lang:language,history:engine=="agent" ? []:pairs,voice:voice))
        guard data.count<=155648,text.utf8.count<=68000 else{throw RelayFailure("Redueix la pregunta o la memòria.")}
        let result=try await send("ask",token:token,body:data)
        let reply=try JSONDecoder().decode(Reply.self,from:result).answer.trimmingCharacters(in:.whitespacesAndNewlines)
        guard !reply.isEmpty,reply.unicodeScalars.count<=16000 else{throw RelayFailure("No s’ha rebut una resposta vàlida.")}
        return reply
    }
}
