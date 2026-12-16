import Foundation
import AVFoundation

@main struct AppleTests {
    static func rejects(_ work: () throws -> Void) {
        do { try work(); preconditionFailure("Accepted an invalid message") } catch { }
    }
    @MainActor static func main() async throws {
        let directory = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try FileManager.default.createDirectory(at:directory,withIntermediateDirectories:true)
        defer { try? FileManager.default.removeItem(at:directory) }
        let frames=try Data(contentsOf:URL(fileURLWithPath:"build/apple/voice.dat"))
        let appearance=Appearance.parse("H1432:L·luna")
        precondition(appearance?.pixel==true && appearance?.color==4 && appearance?.language==2)
        precondition(appearance?.packet=="H1432:L·luna")
        for invalid in ["H1402:","H2413:A","H1500:A","H0024:Llum","H1011:🎤","H1012:a\n", "H1002:"+String(repeating:"ç",count:13)] {
            precondition(Appearance.parse(invalid)==nil)
        }
        let receiver=WatchLink()
        receiver.process(Data("H1002:Gessamí".utf8))
        precondition(receiver.appearance?.name=="Gessamí")
        let message="Avui tens reunió a les deu i després pots anar a recollir el llibre a la biblioteca."
        let body=String(repeating:"Àngela 🍊 ",count:100).trim
        let fragments=VoiceWire.answer(body)
        precondition(fragments.first!.hasPrefix("Z+") && fragments.last!.hasPrefix("Z."))
        precondition(fragments.allSatisfy{$0.utf8.count<=158} && fragments.map{String($0.dropFirst(2))}.joined()==body)
        precondition(VoiceWire.answer(body+body).last!.hasSuffix("…"))
        precondition(VoiceWire.answer("Hola.\nAdeu!")==["Z=Hola. Adeu!"])
        let pages=VoiceWire.pages(message,samples:160000)
        precondition(pages.count>1 && pages[0].offset==0 && pages.map(\.text).joined(separator:" ")==message)
        precondition(VoiceWire.pages(String(repeating:"🍊",count:80),samples:50000).allSatisfy{$0.text.utf8.count<=144})
        var codec=VoiceWire(), reply=VoiceWire(), samples=[Int16]()
        for j in 0..<800 {
            var block=frames.subdata(in:j*165..<(j+1)*165)
            try codec.receive(block,samples:&samples)
            var pcm=[Int16]()
            for i in 0..<320 { let value:Int=i*2027+j*199; pcm.append(Int16(value%37000-18500)) }
            block[0]=80
            precondition(block==reply.send(pcm[...]))
        }
        precondition(samples.count==256000)
        let recovered=directory.appendingPathComponent("rescued")
        try FileManager.default.createDirectory(at:recovered,withIntermediateDirectories:true)
        let orphan=recovered.appendingPathComponent("take-"+UUID().uuidString+".wav")
        var dataCut=try Sound.localAudio(samples)
        let player=try AVAudioPlayer(data:dataCut)
        precondition(abs(player.duration-16)<0.001)
        dataCut.replaceSubrange(4..<8,with:[0,0,0,0])
        dataCut.replaceSubrange(40..<44,with:[0,0,0,0])
        try dataCut.write(to:orphan)
        try Data("1000\n2000".utf8).write(to:orphan.appendingPathExtension("marks"))
        let privateAudio=recovered.appendingPathComponent("question-"+UUID().uuidString+".wav")
        try dataCut.write(to:privateAudio)
        let recording=Pocket(directory:recovered)
        precondition(recording.library.notes.count==1 && recording.library.notes[0].marks=="1000\n2000")
        precondition(!FileManager.default.fileExists(atPath:privateAudio.path))
        let rescued=try Sound.question(recording.url(recording.library.notes[0]))
        precondition(rescued.count==samples.count)
        print("Apple · phone WAV voice answer, interrupted note recovery, original marks and prompt deletion OK")
        var malformed=VoiceWire(), bad=Data(frames.prefix(165)), blank=[Int16]()
        bad[1]=7
        rejects { try malformed.receive(bad,samples:&blank) }
        bad[1]=0;bad[4]=89
        rejects { try malformed.receive(bad,samples:&blank) }
        let watch=URL(fileURLWithPath:"build/test.ogg")
        let data=try Data(contentsOf:watch)
        let note=try Transfer("ogg",directory:directory)
        try note.append(Data([77,0]+Array("250\n".utf8)))
        var seq:UInt8=1
        for start in stride(from:0,to:data.count,by:172) {
            var packet=Data([79,seq])
            packet.append(data[start..<min(start+172,data.count)])
            try note.append(packet)
            seq &+= 1
        }
        precondition(note.markers==Data("250\n".utf8))
        let copy=directory.appendingPathComponent("copy.ogg")
        rejects { try note.finish("1,0",destination:copy) }
        var crc=CRC32()
        crc.update(Data("123456789".utf8))
        precondition(crc.hex=="cbf43926")
        crc=CRC32();crc.update(data)
        try note.finish("\(data.count),\(crc.hex)",destination:copy)
        let wav=directory.appendingPathComponent("note.wav")
        try Sound.unpack(copy,to:wav)
        let file=try AVAudioFile(forReading:wav)
        precondition(file.length>=47500 && file.length<=48000)
        let pcm=AVAudioPCMBuffer(pcmFormat:file.processingFormat,frameCapacity:48000)!
        try file.read(into:pcm)
        let signal=try Sound.convert(pcm)
        precondition(signal.contains(where:{abs(Int($0))>5000}))
        var corrupted=data
        corrupted[corrupted.count-12] ^= 1
        try corrupted.write(to:copy)
        rejects { try Sound.unpack(copy,to:wav) }
        try data.dropLast().write(to:copy)
        rejects { try Sound.unpack(copy,to:wav) }
        let providers:[Provider]=[.openai,.claw,.anthropic,.router,.custom]
        for provider in providers {
            let config=Profile(provider:provider,url:"https://example.invalid/v1/chat/completions",model:"candidate")
            let req=try Assistant.request(config,token:"fixture",system:"system",conversation:[Turn(role:"user",content:"Bon dia")])
            let anthropic=provider == .anthropic
            precondition(req.url?.scheme=="https" && req.httpMethod=="POST" && req.url?.absoluteString==config.address)
            let header=req.value(forHTTPHeaderField:anthropic ? "x-api-key":"Authorization")
            precondition(header==(anthropic ? "fixture":"Bearer fixture"))
            let obj=try JSONSerialization.jsonObject(with:req.httpBody!) as! [String:Any]
            let messages=obj["messages"] as! [[String:String]]
            precondition(messages.count==(anthropic ? 1:2))
            let example=anthropic ? #"{"content":[{"type":"text","text":"Bon dia"}]}"# : #"{"choices":[{"message":{"content":"Bon dia"}}]}"#
            let reply=try Assistant.response(Data(example.utf8),anthropic:anthropic)
            precondition(reply=="Bon dia")
        }
        for badURL in ["http://example.invalid/api","https://user:pass@example.invalid/v1","https://example.invalid/api?q=1","https://example.invalid/api#token","https://example.invalid"] {
            rejects {try Profile(provider:.claw,url:badURL,model:"test").validate()}
        }
        let source=directory.appendingPathComponent("pocket",isDirectory:true)
        let store=Pocket(directory:source)
        precondition(store.library.profile.provider == .none)
        store.importFile(watch)
        precondition(store.library.notes.count==1 && store.selected != nil)
        var first=store.library.notes[0],last=store.library.notes[0]
        first.transcript=String(repeating:"El gat dorm a la porta. ",count:1600)+"L’última factura va ser de 146 euros."
        last.transcript="L’any anterior van ser 123 euros."
        let comparison=try NoteReview([first,last],question:"Quants euros costava la factura?",profile:Profile(provider:.apple))
        precondition(comparison.calls==1 && comparison.partial && comparison.reports[0].contains("146") && comparison.reports[0].contains("123"))
        let overview=try NoteReview([first],question:"Resumeix",profile:Profile(provider:.apple),summary:true)
        var sent=[String]()
        let answer=try await overview.run { text in sent.append(text);return "Resum" }
        precondition(sent.count==overview.calls && sent.contains{$0.contains("146 euros")} && answer=="Resum")
        let tags=Turn(role:"assistant",content:"Result",localOnly:true,sources:[first.id])
        let persisted=try JSONDecoder().decode(Turn.self,from:JSONEncoder().encode(tags))
        precondition(persisted==tags && persisted.localOnly==true)
        print("Apple · local passage selection, last line of a long note, bounded complete summaries, source links OK")
        store.library.turns=[Turn(role:"user",content:"private test")]
        store.library.shareMemory=true
        store.pending.provider = .apple
        store.configure()
        precondition(store.library.turns.count==1 && store.library.contextStart==1 && !store.library.shareMemory)
        store.save()
        let guest=Pocket(directory:source)
        precondition(guest.library.notes.count==1 && guest.library.contextStart==1 && !guest.library.shareMemory)
        guest.remove(guest.library.notes[0])
        precondition(guest.library.notes.isEmpty)
        let weather=HourlyWeather(hourly:.init(time:[1,3601,7201,10801],temperature_2m:[-1.6,14.4,22,32],weather_code:[0,1,3,95]))
        let weatherPacket=try weather.wire(332,now:200)
        precondition(weatherPacket=="W332,1,-2,0,14,1,22,3,32,95")
        rejects {_=try weather.wire(1,now:360000)}
        if CommandLine.arguments.contains("--weather") {
            let recent=try await HourlyWeather.fetch("119,419800,28200")
            precondition(recent.hasPrefix("W119,") && recent.split(separator:",").count==10)
            print("Apple · live four-hour forecast through Open-Meteo OK")
        }
        let actions=try String(contentsOfFile:"tests/intents.tsv",encoding:.utf8)
        for row in actions.split(separator:"\n") {
            let item=row.components(separatedBy:"\t")
            let a=LocalAction.parse(item[0])
            precondition((a?.kind ?? "?")==item[1] && (a?.value ?? "")==(item.count==3 ? item[2]:""),"Action error on "+item[0])
        }
        guest.answer("Afegeix llet a la llista de la compra")
        for _ in 0..<20 where guest.prompt==nil {try await Task.sleep(nanoseconds:5_000_000)}
        let ask=guest.prompt!
        precondition(guest.library.shopping.isEmpty)
        guest.decide(ask.id+"+",fromWatch:true)
        guest.decide("11223344-",fromWatch:false)
        precondition(guest.prompt != nil)
        guest.decide(ask.id+"+",fromWatch:false)
        for _ in 0..<20 where guest.busy {try await Task.sleep(nanoseconds:5_000_000)}
        precondition(guest.library.shopping=="llet" && guest.library.turns.last?.localOnly==true)
        guest.answer("Què tinc a la llista de la compra?")
        for _ in 0..<20 where guest.busy {try await Task.sleep(nanoseconds:5_000_000)}
        precondition(guest.localResult=="llet")
        guest.answer("Recorda que em dic Aleix")
        for _ in 0..<20 where guest.prompt==nil {try await Task.sleep(nanoseconds:5_000_000)}
        let dismiss=guest.prompt!
        guest.decide(dismiss.id+"-",fromWatch:false)
        for _ in 0..<20 where guest.busy {try await Task.sleep(nanoseconds:5_000_000)}
        precondition(guest.library.memory.isEmpty)
        guest.answer("Recorda’m en cinc minuts sortir",language:"ca")
        for _ in 0..<20 where guest.busy {try await Task.sleep(nanoseconds:5_000_000)}
        precondition(guest.library.turns.last?.content==LocalAction.say("u","ca") && guest.library.reminders?.isEmpty != false)
        print("Apple · multilingual commands and local double-check, denial, private list read OK")
        var interim=InterimText()
        precondition(interim.update(" Quin  temps",at:0)=="Quin temps")
        precondition(interim.update("Quin temps fa",at:0.1)==nil)
        precondition(interim.update("Quin temps fa",at:0.19)=="Quin temps fa")
        precondition(interim.update("Quin temps fa",at:1)==nil)
        precondition(guest.library.profile.wrist != true)
        guest.watch.process(Data("Bca".utf8))
        for i in 0..<12 {guest.watch.process(frames.subdata(in:i*165..<(i+1)*165))}
        guest.watch.process(Data("F".utf8))
        precondition(guest.status.contains("Activa") && !guest.busy)
        var received=0,blocks=0
        guest.watch.startInput={language in precondition(language=="ca")}
        guest.watch.incoming={pcm in precondition(pcm.count==320);blocks+=1}
        guest.watch.voice={audio,language in precondition(language=="ca"); received=audio.count}
        guest.watch.process(Data("Bca".utf8))
        for i in 0..<12 { guest.watch.process(frames.subdata(in:i*165..<(i+1)*165)) }
        guest.watch.process(Data("F".utf8))
        precondition(received==3840 && blocks==12)
        received=0
        guest.watch.process(Data("Bca".utf8))
        guest.watch.process(frames.subdata(in:165..<330))
        guest.watch.process(Data("F".utf8))
        precondition(received==0)
        var alerts=AlertChoices()
        alerts.apps=["net.sample.test","invalid \\","some\napp.text","com.apple.mobilephone"]
        precondition(alerts.commands==["Y-"])
        alerts.enabled=true;alerts.calls=true
        precondition(alerts.commands==["Y0","Y+com.apple.mobilephone","Y+net.sample.test","Y5"])
        guest.watch.alerts=alerts
        guest.watch.process(Data("Y+org.mica.notes".utf8))
        guest.watch.process(Data("Y+bad. app".utf8))
        precondition(guest.watch.known.contains("org.mica.notes") && !guest.watch.known.contains("bad. app"))
        guest.watch.process(Data("Y=".utf8))
        precondition(guest.watch.alertStatus.hasPrefix("Avisos actius"))
        print("Apple · iPhone ANCS app allowlist, prompts and status OK")
        print("Apple · five API formats, URL restrictions, profile isolation, local note lifecycle, synthetic watch OK")
        if CommandLine.arguments.contains("--tts") {
            let output=VoiceOutput()
            let audio=try await output.make("Bon dia, som a Girona.",language:"ca")
            precondition(audio.count>4800 && audio.contains(where:{abs(Int($0))>700}))
            let out=URL(fileURLWithPath:"build/apple/speech.wav")
            try Sound.wav(out).write(from:Sound.pcm(audio))
            print("Catalan voice ·",audio.count,"PCM samples")
        }
        print("Apple · 800 ADPCM packets match C++ both ways, note CRC, markers, 3s Opus, signal, corruption and truncation OK")
    }
}
