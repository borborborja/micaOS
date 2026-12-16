import Foundation

struct PocketError: LocalizedError {
    let errorDescription: String?
    init(_ text: String) { errorDescription = text }
}

// The first 5 bytes of each 20 ms IMA ADPCM packet carry the type, sequence,
// predictor and step index. A frame never depends on earlier audio.
struct VoiceWire {
    static func answer(_ text:String)->[String] {
        let sections=text.components(separatedBy:.controlCharacters).joined(separator:" ")
        var value=sections.split(whereSeparator:\.isWhitespace).joined(separator:" ")
        if value.utf8.count>1840 {value=value.clipped(1837)+"…"}
        var parts=[String](),chunk=""
        for code in value.unicodeScalars {
            if chunk.utf8.count+code.utf8.count>156 {parts.append(chunk);chunk=""}
            chunk.unicodeScalars.append(code)
        }
        if !chunk.isEmpty {parts.append(chunk)}
        return parts.enumerated().map { i,part in
            let kind=parts.count==1 ? "=" : i==0 ? "+" : i==parts.count-1 ? "." : "-"
            return "Z"+kind+part
        }
    }
    // Local speech synthesizers do not provide common word timestamps.
    // Time short subtitles by their position in the text sent to speech.
    static func pages(_ text:String, samples:Int)->[(offset:Int,text:String)] {
        let line=Array(text.prefix(420).split(whereSeparator:\.isWhitespace).joined(separator:" "))
        var start=0, result:[(offset:Int,text:String)]=[]
        while start<line.count {
            var end=min(start+42,line.count)
            if end<line.count, let boundary=line[(start+18)...end].lastIndex(of:" "){end=boundary}
            while end>start+1 && String(line[start..<end]).utf8.count>144 {end-=1}
            let segment=String(line[start..<end]).clipped(144)
            if !segment.isEmpty {result.append((start*samples/line.count,segment))}
            start=end+(end<line.count && line[end]==" " ? 1:0)
        }
        return result
    }
    private static let table = [
        7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,
        97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,
        724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,
        4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,
        18500,20350,22385,24623,27086,29794,32767
    ]
    private static let shift = [-1,-1,-1,-1,2,4,6,8]
    private var value = 0, index = 0
    private var sequence: UInt8 = 0
    @discardableResult private mutating func decode(_ n: Int) -> Int16 {
        let step = Self.table[index]
        var diff = step >> 3
        if n & 4 != 0 { diff += step }
        if n & 2 != 0 { diff += step >> 1 }
        if n & 1 != 0 { diff += step >> 2 }
        value = min(32767,max(-32768,value + (n & 8 == 0 ? diff : -diff)))
        index = min(88,max(0,index + Self.shift[n & 7]))
        return Int16(value)
    }
    private mutating func encode(_ s: Int16) -> UInt8 {
        var step = Self.table[index], d = Int(s)-value, code = 0
        if d<0 { code = 8; d = -d }
        for bit in [4,2,1] {
            if d>=step { code |= bit; d -= step }
            step >>= 1
        }
        decode(code)
        return UInt8(code)
    }
    mutating func receive(_ data: Data, samples: inout [Int16]) throws {
        let bytes = [UInt8](data)
        guard bytes.count==165, bytes[0]==86, bytes[1]==sequence, bytes[4]<=88, samples.count<256000 else {
            throw PocketError("S’ha interromput l’àudio. Repeteix la pregunta.")
        }
        value = Int(Int16(bitPattern: UInt16(bytes[2]) | (UInt16(bytes[3]) << 8)))
        index = Int(bytes[4])
        sequence &+= 1
        for b in bytes.dropFirst(5) {
            samples.append(decode(Int(b & 15)))
            samples.append(decode(Int(b >> 4)))
        }
    }
    mutating func send(_ pcm: ArraySlice<Int16>) -> Data {
        var output = Data([80,sequence,UInt8(truncatingIfNeeded:value),UInt8(truncatingIfNeeded:value>>8),UInt8(index)])
        sequence &+= 1
        var i = pcm.makeIterator()
        for _ in 0..<160 {
            let lo = encode(i.next() ?? 0)
            output.append(lo | (encode(i.next() ?? 0)<<4))
        }
        return output
    }
}
struct RemoteNote: Identifiable {
    let id: UInt32
    let frames: UInt32
    let kind: Int
    let date: Date?
    static let kinds = ["Nota de veu","Reunió","Idea","Somni","Estèreo"]
    var label: String { "R\(id) · \(Self.kinds[kind]) · \(frames/24000)s" }
    init?(_ line: String) {
        let parts = line.split(separator:",")
        guard parts.count==4, let n=UInt32(parts[0]), n>0, let count=UInt32(parts[1]),
              let k=Int(parts[2]), Self.kinds.indices.contains(k), let utc=UInt32(parts[3]) else { return nil }
        id=n; frames=count; kind=k
        date = utc>0 ? Date(timeIntervalSince1970:Double(utc)) : nil
    }
}

struct CRC32 {
    private static let crc: [UInt32] = (0...255).map { seed in
        var c=UInt32(seed)
        for _ in 0..<8 { c = (c>>1) ^ (c&1==0 ? 0 : 0xedb88320) }
        return c
    }
    private var state: UInt32 = .max
    mutating func update(_ data: Data) {
        for byte in data { state = (state>>8) ^ Self.crc[Int((state ^ UInt32(byte)) & 255)] }
    }
    var hex: String { String(format:"%08x",~state) }
}

final class Transfer {
    private var crc = CRC32()
    private var seq: UInt8 = 0
    private let file: FileHandle
    private let partial: URL
    let ext: String
    private(set) var markers = Data()
    private(set) var length = 0
    init(_ type: String, directory: URL) throws {
        guard ["ogg","wav"].contains(type) else { throw PocketError("Format desconegut") }
        ext=type
        partial = directory.appendingPathComponent(UUID().uuidString+".part")
        guard FileManager.default.createFile(atPath:partial.path,contents:nil,attributes:[.posixPermissions:0o600]) else {
            throw PocketError("No s’ha pogut obrir el fitxer temporal.")
        }
        file=try FileHandle(forWritingTo:partial)
    }
    deinit { try? file.close(); try? FileManager.default.removeItem(at:partial) }
    func append(_ packet: Data) throws {
        guard packet.count>=3,packet.count<=174, packet[1]==seq else { throw PocketError("Falta un paquet de la nota.") }
        seq &+= 1
        let payload = packet.dropFirst(2)
        if packet.first==77 {
            guard markers.count+payload.count<=500000 else { throw PocketError("Hi ha massa marques.") }
            markers.append(payload)
        } else if packet.first==79 {
            length+=payload.count
            guard length<=18000000 else { throw PocketError("Baixa la nota des del panell web.") }
            try file.write(contentsOf:payload)
            crc.update(payload)
        } else { throw PocketError("Dades desconegudes.") }
    }
    func finish(_ stamp: String,destination: URL) throws {
        guard length>0,stamp=="\(length),\(crc.hex)" else { throw PocketError("La nota està incompleta.") }
        try file.synchronize()
        try file.close()
        try FileManager.default.moveItem(at:partial,to:destination)
    }
}

extension String {
    func clipped(_ max: Int) -> String {
        String(decoding: utf8.prefix(max), as: UTF8.self).trimmingCharacters(in:CharacterSet(charactersIn:"\u{fffd}"))
    }
    var clean: String { replacingOccurrences(of:"\t",with:" ").replacingOccurrences(of:"\n",with:" ").replacingOccurrences(of:"\r",with:" ") }
    var trim: String { trimmingCharacters(in:.whitespacesAndNewlines) }
}

struct Appearance:Equatable {
    var name="Mica"
    var pixel=true
    var color=0,face=0,language=2

    var packet:String? {
        let title=name.trimmingCharacters(in:.whitespaces).precomposedStringWithCanonicalMapping
        guard (0..<5).contains(color),(0..<4).contains(face),(0..<4).contains(language),
              (1...24).contains(title.utf8.count),
              title.unicodeScalars.allSatisfy({ (32...126).contains($0.value) ||
                "ÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·".unicodeScalars.contains($0) }) else {return nil}
        return "H\(pixel ? 1:0)\(color)\(face)\(language):\(title)"
    }
    static func parse(_ raw:String)->Self? {
        let bytes=Array(raw.utf8)
        guard (7...30).contains(bytes.count),bytes[0]==72,bytes[5]==58,
              let name=String(bytes:bytes.dropFirst(6),encoding:.utf8) else {return nil}
        let result=Self(name:name,pixel:bytes[1]==49,color:Int(bytes[2])-48,
                        face:Int(bytes[3])-48,language:Int(bytes[4])-48)
        return result.packet==raw ? result:nil
    }
}
