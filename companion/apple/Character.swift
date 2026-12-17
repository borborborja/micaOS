import Foundation

struct Appearance:Equatable {
    var name="Mica"
    var pixel=true
    var color=0,face=0,language=2

    var packet:String? {
        let title=name.trimmingCharacters(in:.whitespaces).precomposedStringWithCanonicalMapping
        guard (0..<5).contains(color),(0..<10).contains(face),(0..<4).contains(language),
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

extension Appearance {
    static let palette=["Menta","Préssec","Cel","Corall","Lila"]
    func localized(_ english:String,_ spanish:String,_ catalan:String,_ italian:String)->String {
        switch language {
        case 0:return english
        case 1:return spanish
        case 3:return italian
        default:return catalan
        }
    }
}

/// A short-lived cue for an animation. No sample, stage or duration is written
/// to the character's preferences or included in the connectivity packet.
struct NightCue:Equatable {
    let sleepy:Bool
    let bedtime:Int?
    static let neutral=Self(sleepy:false,bedtime:nil)

    static func make(_ samples:[DateInterval],at now:Date,using calendar:Calendar = .current)->Self {
        guard !samples.isEmpty else {return .neutral}
        let midnight=calendar.startOfDay(for:now)
        var onset=[Int](),lastNight:TimeInterval?
        for offset in 0..<7 {
            guard let day=calendar.date(byAdding:.day,value:-offset,to:midnight),
                  let evening=calendar.date(byAdding:.hour,value:-6,to:day),
                  let morning=calendar.date(bySettingHour:12,minute:0,second:0,of:day)
            else {continue}
            // Intersect local evening and morning, then union overlapping sources.
            let parts=samples.compactMap { sample -> DateInterval? in
                let low=max(evening,sample.start), high=min(sample.end,morning,now)
                return high>low ? DateInterval(start:low,end:high):nil
            }.sorted{$0.start<$1.start}
            guard let first=parts.first else {continue}
            var last=first.end,asleep=first.duration
            for part in parts.dropFirst() {
                let start=max(last,part.start)
                if start<part.end {asleep+=part.end.timeIntervalSince(start)}
                last=max(last,part.end)
            }
            guard asleep>=3600 else {continue}
            if offset==0 {lastNight=asleep}
            var minute=calendar.component(.hour,from:first.start)*60+calendar.component(.minute,from:first.start)
            if minute<12*60 {minute+=24*60}
            onset.append(minute)
        }
        let bedtime=onset.count>=3 ? onset.sorted()[onset.count/2]%1440:nil
        return Self(sleepy:lastNight.map{$0 < 6*3600} ?? false,bedtime:bedtime)
    }
    func isEvening(_ minute:Int)->Bool {
        guard let bedtime else {return minute>=22*60 || minute<6*60}
        let delta=(minute+1440-bedtime)%1440
        return delta>=1400 || delta<360
    }
}

struct WristLife {
    enum Mood:Int {case calm,joy,curious,sleepy}
    enum Action:Int,CaseIterable {
        case none,breakfast,read,bubbles,music,stars,rest
        var icon:String {
            switch self {
            case .none:return "sparkle"
            case .breakfast:return "cup.and.saucer.fill"
            case .read:return "book.fill"
            case .bubbles:return "bubbles.and.sparkles.fill"
            case .music:return "music.note"
            case .stars:return "sparkles"
            case .rest:return "moon.stars.fill"
            }
        }
        func title(in a:Appearance)->String {
            switch self {
            case .none:return a.name
            case .breakfast:return a.localized("Breakfast","Desayuno","Esmorzar","Colazione")
            case .read:return a.localized("One more page","Otra página","Una pàgina més","Un’altra pagina")
            case .bubbles:return a.localized("Bubbles","Burbujas","Bombolles","Bolle")
            case .music:return a.localized("Humming","Tarareando","Taral·lejant","Canticchio")
            case .stars:return a.localized("Stargazing","Contando estrellas","Comptant estrelles","Conto le stelle")
            case .rest:return a.localized("Good night","Buenas noches","Bona nit","Buonanotte")
            }
        }
    }
    struct Snapshot:Equatable {
        var mood:Mood
        var activity:Action
        var eyesClosed:Bool
        var tilt:Double
        var lift:Double
        var pulse:Double
    }
    var day=0
    var contacts=0
    var disposition=0.25
    private var touched=Date.distantPast
    private var curiosity=0.0

    mutating func interact(_ date:Date,stroke:Bool,using calendar:Calendar = .current) {
        let start=Int(calendar.startOfDay(for:date).timeIntervalSince1970)
        if start != day {day=start;contacts=0}
        let dt=date.timeIntervalSince(touched)
        if (0..<0.15).contains(dt){return}
        let aim=stroke ? 0.9:0.36
        disposition=max(0,min(1,disposition*0.964+aim*0.036))
        curiosity=stroke ? 0.08:1
        touched=date;contacts=min(9999,contacts+1)
    }
    func read(_ date:Date,rest:NightCue = .neutral,quiet:Bool=false,using calendar:Calendar = .current)->Snapshot {
        let hour=calendar.component(.hour,from:date),minute=calendar.component(.minute,from:date)
        let clock=hour*60+minute
        let now=date.timeIntervalSince1970
        let age=max(0,date.timeIntervalSince(touched))
        let tap=exp(-0.88*age)
        let evening=rest.isEvening(clock)
        let sleepy=evening ? 1.0:rest.sleepy && hour<14 ? 0.65:0.0
        let season=Double(calendar.ordinality(of:.day,in:.year,for:date) ?? 0)
        let tick=Int(now/60)
        let novelty=0.5+0.5*sin(0.17*Double(tick)+season)
        // Four tanh neurons and a four-class linear readout. Hand-set
        // weights keep mood offline. Repeated strokes bias the next state.
        let warmth=tanh(1.9*tap+0.8*disposition-0.42)
        let explore=tanh(1.4*novelty+1.6*curiosity*tap-0.83)
        let fatigue=tanh(2.4*sleepy-2.0*tap-0.68)
        let energy=tanh(tap*2+0.2*novelty-sleepy-0.22)
        let scores=[0.35-warmth*0.22,1.3*warmth+energy*0.5-0.1,0.84*explore+0.6*energy,1.36*fatigue-0.5*energy]
        let mood=Mood(rawValue:scores.indices.max(by:{scores[$0]<scores[$1]}) ?? 0) ?? .calm
        let event=(tick/11)*31+Int(season)*17
        var action:Action = .none
        if age>3 && evening && (clock+event)%7==0 {action = .rest}
        else if age>3 && !evening && (tick%11)==event%11 {
            let opportunities:[Action]=hour<11 ? [.breakfast,.read]:hour<19 ? [.bubbles,.read,.music]:[.music,.stars]
            action=opportunities[abs(event)%opportunities.count]
        }
        let inactive=mood == .sleepy
        let blink=now.truncatingRemainder(dividingBy:3.85)>3.71
        return Snapshot(mood:mood,activity:action,eyesClosed:inactive || (!quiet && blink),
                        tilt:quiet ? 0:sin(now*1.6)*2.1+tap*11*sin(8*age),
                        lift:quiet ? 0:2*sin(now*2.7)+tap*5,
                        pulse:quiet ? 1:1+tap*0.12*abs(cos(6*age)))
    }
}
