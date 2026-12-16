import Foundation
import SwiftUI
import AppKit

@MainActor @main struct WristTests {
    static func main() throws {
        var calendar=Calendar(identifier:.gregorian)
        calendar.timeZone=TimeZone(identifier:"Europe/Madrid")!
        func date(_ day:Int,_ h:Int,_ min:Int=0)->Date {
            calendar.date(from:DateComponents(year:2026,month:12,day:day,hour:h,minute:min))!
        }
        let now=date(16,11,45)
        let samples=[
            DateInterval(start:date(15,23,30),end:date(16,4,0)),
            DateInterval(start:date(16,0,10),end:date(16,4,0)),
            DateInterval(start:date(14,23,55),end:date(15,8,15)),
            DateInterval(start:date(14,0,10),end:date(14,6,0)),
            DateInterval(start:date(11,23,0),end:date(12,6,15)),
        ]
        let cue=NightCue.make(samples,at:now,using:calendar)
        precondition(cue.sleepy && cue.bedtime==23*60+55)
        precondition(cue.isEvening(23*60+40) && cue.isEvening(2*60) && !cue.isEvening(14*60))
        precondition(NightCue.make([],at:now,using:calendar) == .neutral)
        let slept=samples+[DateInterval(start:date(16,3),end:date(16,7))]
        precondition(!NightCue.make(slept,at:now,using:calendar).sleepy)
        var life=WristLife()
        precondition(life.read(now,rest:cue,using:calendar).mood == .sleepy)
        let before=life.disposition
        let sleep=life.read(date(16,2),using:calendar)
        precondition(sleep.eyesClosed && sleep.mood == .sleepy)
        let clock=date(16,12,21)
        life.interact(clock,stroke:true,using:calendar)
        life.interact(clock,stroke:true,using:calendar)
        precondition(life.contacts==1 && life.disposition>before)
        let smile=life.read(clock.addingTimeInterval(0.18),using:calendar)
        precondition(smile.mood == .joy)
        let quiet=life.read(clock,quiet:true,using:calendar)
        precondition(quiet.tilt==0 && quiet.lift==0 && quiet.pulse==1)
        life.interact(date(17,12,10),stroke:false,using:calendar)
        precondition(life.contacts==1)
        var seen=Set<Int>(),animated=0
        for minute in 0..<(7*1440) {
            let time=date(17,0).addingTimeInterval(Double(minute*60))
            let motion=life.read(time,using:calendar)
            seen.insert(motion.activity.rawValue)
            if motion.activity != .none {animated+=1}
        }
        precondition(seen.count==WristLife.Action.allCases.count && animated<7*1440/5)
        for act in WristLife.Action.allCases {
            precondition(NSImage(systemSymbolName:act.icon,accessibilityDescription:nil) != nil,act.icon)
            for i in 0..<4 {precondition(!act.title(in:Appearance(language:i)).isEmpty)}
        }
        precondition(Appearance.parse("H1402:Flama") != nil && Appearance.parse("H1x02:No")==nil)
        print("Wrist · overlapping sleep samples, midnight, crown, touch, all seven activities, reduced motion and four languages OK")
        if CommandLine.arguments.contains("--render") {
            NSApplication.shared.setActivationPolicy(.prohibited)
            let shot=HStack(spacing:16) {
                WristFace(appearance:Appearance(),time:clock,motion:smile,dim:false)
                WristFace(appearance:Appearance(name:"Flama",color:3),time:now,
                          motion:.init(mood:.calm,activity:.read,eyesClosed:false,tilt:1,lift:0,pulse:1),dim:false)
                WristFace(appearance:Appearance(name:"Llum",color:4),time:date(16,23,56),
                          motion:.init(mood:.sleepy,activity:.rest,eyesClosed:true,tilt:-3,lift:0,pulse:1),dim:false)
            }.frame(width:692,height:245).background(Color.black).environment(\.locale,Locale(identifier:"ca"))
            let renderer=ImageRenderer(content:shot)
            renderer.isOpaque=true;renderer.scale=2
            let image=NSBitmapImageRep(cgImage:renderer.cgImage!)
            let data=image.representation(using:.png,properties:[:])!
            try data.write(to:URL(fileURLWithPath:"build/previews/apple-wrist.png"))
        }
    }
}
