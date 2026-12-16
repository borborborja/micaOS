import AVFoundation
import Foundation
import Speech

enum Sound {
    static let target = AVAudioFormat(standardFormatWithSampleRate:16000,channels:1)!
    static let languages = ["ca":"ca-ES","en":"en-US","es":"es-ES","it":"it-IT"]
    static func pcm(_ values: [Int16]) throws -> AVAudioPCMBuffer {
        guard !values.isEmpty, let buf = AVAudioPCMBuffer(pcmFormat:target,frameCapacity:UInt32(values.count)),
              let p = buf.floatChannelData?[0] else { throw PocketError("No s’ha rebut veu.") }
        buf.frameLength = buf.frameCapacity
        for (i,s) in values.enumerated() { p[i]=Float(s)/32768 }
        return buf
    }
    static func wav(_ url: URL) throws -> AVAudioFile {
        try AVAudioFile(forWriting:url,settings:[
            AVFormatIDKey:kAudioFormatLinearPCM, AVSampleRateKey:16000.0, AVNumberOfChannelsKey:1,
            AVLinearPCMBitDepthKey:16,AVLinearPCMIsFloatKey:false,AVLinearPCMIsBigEndianKey:false
        ],commonFormat:.pcmFormatFloat32,interleaved:false)
    }
    // Read only micaOS mono, one 20 ms packet per segment, with the
    // declared sequence, CRC and end flag. Output is written incrementally.
    static func unpack(_ url: URL, to output: URL) throws {
        let media = try Data(contentsOf:url,options:.mappedIfSafe)
        let bad = PocketError("Ogg incomplet o incompatible. Importa el WAV del panell web.")
        guard media.count<=18000000, media.count>100,
              let src=AVAudioFormat(settings:[AVFormatIDKey:kAudioFormatOpus,AVSampleRateKey:48000.0,AVNumberOfChannelsKey:1]),
              let dec=AVAudioConverter(from:src,to:target),
              let buf=AVAudioPCMBuffer(pcmFormat:target,frameCapacity:320) else { throw bad }
        let block=AVAudioCompressedBuffer(format:src,packetCapacity:1,maximumPacketSize:40)
        let file=try wav(output)
        var pos=0, seq:UInt32=0, end=false
        let serial = media[14..<18]
        let u32: (Int) -> UInt32 = { offset in
            var n:UInt32=0
            for i in 0..<4 { n |= UInt32(media[offset+i]) << (8*i) }
            return n
        }
        let table:[UInt32]=(0...255).map { seed in
            var c=UInt32(seed)<<24
            for _ in 0..<8 { c=(c<<1) ^ ((c>>31)==1 ? 0x04c11db7 : 0) }
            return c
        }
        while pos<media.count {
            try Task.checkCancellation()
            guard !end, pos+27<=media.count, media[pos..<pos+4].elementsEqual("OggS".utf8),
                  media[pos+4]==0, media[pos+14..<pos+18]==serial, u32(pos+18)==seq else { throw bad }
            let n=Int(media[pos+26]), flags=media[pos+5]
            guard n>0,n<=50,pos+27+n<=media.count else { throw bad }
            let lengths=media[pos+27..<pos+27+n]
            var start=pos+27+n
            let stop=start+lengths.reduce(0){ $0+Int($1) }
            guard stop<=media.count else { throw bad }
            var hash:UInt32=0
            for j in pos..<stop {
                let b:UInt8=(j>=pos+22 && j<pos+26) ? 0 : media[j]
                hash=(hash << 8) ^ table[Int((hash>>24)^UInt32(b))]
            }
            guard hash==u32(pos+22) else { throw bad }
            if seq<2 {
                let label=seq==0 ? "OpusHead" : "OpusTags"
                guard n==1,stop>=start+10,media[start..<start+8].elementsEqual(label.utf8),
                      seq==1 || (media[start+9]==1 && flags==2) else { throw bad }
            } else {
                guard flags==0 || flags==4, lengths.allSatisfy({$0==40}) else { throw bad }
                end=flags==4
                for _ in 0..<n {
                    media.copyBytes(to:block.data.assumingMemoryBound(to:UInt8.self),from:start..<start+40)
                    start+=40
                    block.byteLength=40
                    block.packetCount=1
                    block.packetDescriptions?.pointee = AudioStreamPacketDescription(mStartOffset:0,mVariableFramesInPacket:960,mDataByteSize:40)
                    var once=false
                    var error:NSError?
                    let result=dec.convert(to:buf,error:&error) { _,state in
                        guard !once else {state.pointee = .noDataNow; return nil}
                        once=true
                        state.pointee = .haveData
                        return block
                    }
                    guard result != .error, error==nil, once else { throw bad }
                    if buf.frameLength>0 { try file.write(from:buf) }
                }
            }
            pos=stop; seq+=1
        }
        guard end,seq>2 else { throw bad }
    }
    static func convert(_ pcm: AVAudioPCMBuffer) throws -> [Int16] {
        let length=Double(pcm.frameLength)/pcm.format.sampleRate
        guard length>0, length<65, let converter=AVAudioConverter(from:pcm.format,to:target),
              let output=AVAudioPCMBuffer(pcmFormat:target,frameCapacity:UInt32(16000*length)+256)
        else { throw PocketError("El format d’àudio no és compatible.") }
        var once=false
        var error:NSError?
        let r=converter.convert(to:output,error:&error) { _,state in
            if once { state.pointee = .endOfStream;return nil }
            once=true
            state.pointee = .haveData
            return pcm
        }
        guard r != .error,let data=output.floatChannelData?[0],error==nil else { throw PocketError("No s’ha pogut convertir la veu.") }
        return (0..<Int(output.frameLength)).map { Int16(max(-32768,min(32767, data[$0]*32767))) }
    }
}

// Partial results can be replaced at every recognition callback. Only a
// final result *after* endAudio is eligible for a conversation.
struct InterimText {
    private var last=""
    private var previous=TimeInterval(-1)
    mutating func update(_ raw:String,at now:TimeInterval)->String? {
        guard now-previous>=0.175 else { return nil }
        let value=raw.split(whereSeparator:{ $0.isWhitespace }).joined(separator:" ")
        guard !value.isEmpty,value != last else { return nil }
        previous=now;last=value
        return String(value.suffix(42))
    }
}
@MainActor final class LiveInput {
    private let req=SFSpeechAudioBufferRecognitionRequest()
    private let recognizer:SFSpeechRecognizer
    private var task:SFSpeechRecognitionTask?
    private var expiry:Task<Void,Never>?
    private var waiting:CheckedContinuation<String?,Never>?
    private var text=InterimText()
    private var closed=false
    init?(_ language:String,preview:@escaping @MainActor (String)->Void) {
        guard SFSpeechRecognizer.authorizationStatus() == .authorized,let id=Sound.languages[language],
              let service=SFSpeechRecognizer(locale:Locale(identifier:id)),
              service.supportsOnDeviceRecognition,service.isAvailable else {return nil}
        recognizer=service
        req.requiresOnDeviceRecognition=true
        req.shouldReportPartialResults=true
        req.addsPunctuation=true
        task=service.recognitionTask(with:req) { [weak self] value, error in
            let raw=value?.bestTranscription.formattedString.trim ?? ""
            let finished=value?.isFinal==true
            Task { @MainActor [weak self] in
                guard let self, !self.closed else {return}
                if error != nil || finished {
                    self.complete(error==nil && finished && self.waiting != nil && !raw.isEmpty ? raw : nil)
                } else if self.waiting==nil,
                          let line=self.text.update(raw,at:ProcessInfo.processInfo.systemUptime) {
                    preview(line)
                }
            }
        }
    }
    func push(_ block:[Int16]) {
        guard !closed,waiting==nil,let pcm=try? Sound.pcm(block) else {return}
        req.append(pcm)
    }
    private func complete(_ result:String?) {
        guard !closed else {return}
        closed=true
        expiry?.cancel();expiry=nil
        task?.cancel();task=nil
        waiting?.resume(returning:result);waiting=nil
    }
    func cancel(){complete(nil)}
    func finish() async -> String? {
        guard !closed,!Task.isCancelled,waiting==nil else {cancel();return nil}
        return await withTaskCancellationHandler(operation:{
            await withCheckedContinuation { pending in
                waiting=pending
                req.endAudio()
                expiry=Task { [weak self] in
                    try? await Task.sleep(nanoseconds:8_000_000_000)
                    if !Task.isCancelled { self?.cancel() }
                }
            }
        },onCancel:{Task { @MainActor [weak self] in self?.cancel() }})
    }
}

@MainActor final class LocalSpeech {
    private var current:SFSpeechRecognitionTask?
    private var pending:CheckedContinuation<String,Error>?
    private var timeout:Task<Void,Never>?
    private var identifier=UUID()
    func cancel() {
        timeout?.cancel();timeout=nil
        identifier=UUID()
        current?.cancel();current=nil
        pending?.resume(throwing:CancellationError());pending=nil
    }
    func recognize(_ pcm:AVAudioPCMBuffer,language:String) async throws -> String {
        let status = await withCheckedContinuation { callback in
            SFSpeechRecognizer.requestAuthorization { callback.resume(returning:$0) }
        }
        try Task.checkCancellation()
        guard status == .authorized else { throw PocketError("Cal permetre el reconeixement de veu als ajustos del sistema.") }
        let id=Sound.languages[language] ?? "ca-ES"
        guard let recognizer=SFSpeechRecognizer(locale:Locale(identifier:id)),recognizer.isAvailable,
              recognizer.supportsOnDeviceRecognition else { throw PocketError("El sistema no té dictat local per a \(id). Comprova els idiomes descarregats.") }
        let req=SFSpeechAudioBufferRecognitionRequest()
        req.requiresOnDeviceRecognition=true
        req.shouldReportPartialResults=false
        req.addsPunctuation=true
        req.append(pcm)
        req.endAudio()
        cancel()
        let token=identifier
        return try await withCheckedThrowingContinuation { cont in
            pending=cont
            timeout=Task { [weak self] in
                try? await Task.sleep(nanoseconds:65_000_000_000)
                guard !Task.isCancelled,let self,self.identifier==token else { return }
                self.pending?.resume(throwing:PocketError("El dictat local ha trigat massa."));self.pending=nil
                self.cancel()
            }
            current=recognizer.recognitionTask(with:req) { [weak self] result,error in
                guard error != nil || result?.isFinal==true else { return }
                let text=result?.bestTranscription.formattedString.trim ?? ""
                Task { @MainActor in
                    guard let self, self.identifier==token else { return }
                    if text.isEmpty { self.pending?.resume(throwing:PocketError("No s’ha entès la veu.")) }
                    else { self.pending?.resume(returning:text) }
                    self.pending=nil
                    self.cancel()
                }
            }
        }
    }
    func transcribe(_ file:URL, language:String, progress:(Int)->Void) async throws -> String {
        let src=try AVAudioFile(forReading:file)
        let size=AVAudioFrameCount(src.processingFormat.sampleRate*40)
        guard src.length>0, size>0, size<=4000000,
              let buffer=AVAudioPCMBuffer(pcmFormat:src.processingFormat,frameCapacity:size) else {
            throw PocketError("No s’ha pogut obrir la nota.")
        }
        var parts:[String]=[]
        while src.framePosition<src.length {
            try Task.checkCancellation()
            try src.read(into:buffer,frameCount:min(size,AVAudioFrameCount(src.length-src.framePosition)))
            guard buffer.frameLength>0 else { break }
            let pcm=try Sound.pcm(Sound.convert(buffer))
            let text=try await recognize(pcm,language:language)
            parts.append(text)
            progress(Int(src.framePosition*100/src.length))
        }
        return parts.joined(separator:"\n")
    }
}

private final class SpeechBuffer {
    private var rate:Double=0
    private var samples=[Float]()
    // AVSpeechSynthesizer invokes this serially, on its own callback queue.
    func take(_ buffer:AVAudioBuffer) throws -> [Int16]? {
        let failure=PocketError("No s’ha pogut sintetitzar la resposta en aquest idioma.")
        guard let pcm=buffer as? AVAudioPCMBuffer else { throw failure }
        if pcm.frameLength>0 {
            let count=Int(pcm.frameLength)
            rate=pcm.format.sampleRate
            guard samples.count<Int(rate*63) else { throw PocketError("La resposta és massa llarga per a la veu.") }
            if let ptr=pcm.floatChannelData?[0] {
                for i in 0..<count { samples.append(ptr[i*pcm.stride]) }
            } else if let ptr=pcm.int16ChannelData?[0] {
                for i in 0..<count { samples.append(Float(ptr[i*pcm.stride])/32768) }
            } else { throw failure }
            return nil
        }
        guard !samples.isEmpty,let format=AVAudioFormat(standardFormatWithSampleRate:rate,channels:1),
              let all=AVAudioPCMBuffer(pcmFormat:format,frameCapacity:UInt32(samples.count)),
              let p=all.floatChannelData?[0] else { throw failure }
        all.frameLength=all.frameCapacity
        p.update(from:samples,count:samples.count)
        return try Sound.convert(all)
    }
}
@MainActor final class VoiceOutput {
    private let synthesizer=AVSpeechSynthesizer()
    private var pending:CheckedContinuation<[Int16],Error>?
    private var timeout:Task<Void,Never>?
    private var token=UUID()
    func stop() {
        token=UUID()
        timeout?.cancel();timeout=nil
        if synthesizer.isSpeaking { synthesizer.stopSpeaking(at:.immediate) }
        pending?.resume(throwing:CancellationError());pending=nil
    }
    private func complete(_ id:UUID,_ result:Result<[Int16],Error>) {
        guard token==id else { return }
        pending?.resume(with:result); pending=nil
        stop()
    }
    func make(_ text:String,language:String) async throws -> [Int16] {
        stop()
        let id=token, code=Sound.languages[language] ?? "ca-ES"
        let available=AVSpeechSynthesisVoice.speechVoices().filter { $0.language.hasPrefix(language) }
        let preferred=AVSpeechSynthesisVoice(language:code)
        guard let voice=preferred ?? available.first, voice.language.hasPrefix(language) else {
            throw PocketError("Instal·la una veu \(code) als ajustos del sistema.")
        }
        let phrase=AVSpeechUtterance(string:String(text.prefix(420)))
        phrase.voice=voice
        let stream=SpeechBuffer()
        return try await withCheckedThrowingContinuation { cont in
            pending=cont
            timeout=Task { [weak self] in
                try? await Task.sleep(nanoseconds:24_000_000_000)
                if !Task.isCancelled { self?.complete(id,.failure(PocketError("La síntesi de veu ha trigat massa."))) }
            }
            synthesizer.write(phrase) { [weak self] buf in
                do {
                    if let samples=try stream.take(buf) {
                        Task { @MainActor in self?.complete(id,.success(samples)) }
                    }
                } catch {
                    Task { @MainActor in self?.complete(id,.failure(error)) }
                }
            }
        }
    }
}

// The microphone writes mono PCM16 directly into the private library directory.
// Only our own in-progress takes are repaired. Imported files are never altered.
extension Sound {
    static var captureSettings:[String:Any] {
        [AVFormatIDKey:kAudioFormatLinearPCM, AVSampleRateKey:16000.0,
         AVNumberOfChannelsKey:1, AVLinearPCMBitDepthKey:16,
         AVLinearPCMIsFloatKey:false, AVLinearPCMIsBigEndianKey:false]
    }
    static func localAudio(_ pcm:[Int16]) throws -> Data {
        guard pcm.count>0,pcm.count<=16000*65 else {throw PocketError("Durada de veu incorrecta.")}
        var bytes=Data()
        func add<T:FixedWidthInteger>(_ x:T) {
            var word=x.littleEndian
            withUnsafeBytes(of:&word){bytes.append(contentsOf:$0)}
        }
        let length=UInt32(pcm.count)*2
        bytes.append(contentsOf:"RIFF".utf8);add(length+36);bytes.append(contentsOf:"WAVEfmt ".utf8)
        add(UInt32(16));add(UInt16(1));add(UInt16(1));add(UInt32(16000));add(UInt32(32000))
        add(UInt16(2));add(UInt16(16));bytes.append(contentsOf:"data".utf8);add(length)
        pcm.withUnsafeBytes { bytes.append(contentsOf:$0) }
        return bytes
    }
    static func question(_ file:URL) throws -> [Int16] {
        let f=try AVAudioFile(forReading:file)
        guard f.length>2400,f.length<=26*16000,let block=AVAudioPCMBuffer(pcmFormat:f.processingFormat,
              frameCapacity:AVAudioFrameCount(f.length)) else {throw PocketError("Repeteix la pregunta.")}
        try f.read(into:block)
        return try convert(block)
    }
    static func repairTake(_ file:URL) throws {
        let invalid=PocketError("No s’ha pogut recuperar una nota interrompuda.")
        guard file.lastPathComponent.hasPrefix("take-"),file.pathExtension=="wav" else {throw invalid}
        let handle=try FileHandle(forUpdating:file)
        defer {try? handle.close()}
        let length=try handle.seekToEnd()
        guard (3244...235000000).contains(length) else {throw invalid}
        try handle.seek(toOffset:0)
        guard let header=try handle.read(upToCount:65536),header.count>=44,header.prefix(4)==Data("RIFF".utf8),
              header[8..<12]==Data("WAVE".utf8) else {throw invalid}
        func size(_ a:Int)->Int {
            (0..<4).reduce(0){$0 | Int(header[a+$1])<<($1*8)}
        }
        func replace(_ at:Int,_ count:Int) throws {
            try handle.seek(toOffset:UInt64(at))
            var value=UInt32(count).littleEndian
            try withUnsafeBytes(of:&value){try handle.write(contentsOf:$0)}
        }
        var offset=12,pcm=false
        while offset+8<=header.count {
            let code=header[offset..<(offset+4)],declared=size(offset+4)
            if code==Data("fmt ".utf8),declared>=16,offset+24<=header.count {
                pcm=size(offset+8)==65537 && size(offset+12)==16000 && size(offset+20)==0x00100002
            } else if code==Data("data".utf8),pcm {
                let available=(Int(length)-offset-8) & ~1
                guard available>=3200 else {throw invalid}
                if declared==0 || declared>available || size(4)==0 || size(4)>Int(length)-8 {
                    try replace(offset+4,available)
                    try replace(4,Int(length)-8)
                    try handle.synchronize()
                }
                let check=try AVAudioFile(forReading:file)
                guard check.length>=1600 else {throw invalid}
                return
            }
            offset+=8+declared+(declared&1)
        }
        throw invalid
    }
    static func activateMicrophone() throws {
        #if os(iOS)
        let session=AVAudioSession.sharedInstance()
        try session.setCategory(.record,mode:.default)
        try session.setActive(true)
        #endif
    }
    static func deactivateMicrophone() {
        #if os(iOS)
        let session=AVAudioSession.sharedInstance()
        try? session.setActive(false,options:.notifyOthersOnDeactivation)
        try? session.setCategory(.soloAmbient)
        #endif
    }
}
