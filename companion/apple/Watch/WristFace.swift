import SwiftUI

/// The watch face can be rendered by the macOS test suite with a fixed clock.
struct WristFace:View {
    let appearance:Appearance
    let time:Date
    let motion:WristLife.Snapshot
    let dim:Bool
    private var icon:String {
        if motion.activity != .none {return motion.activity.icon}
        switch motion.mood {
        case .joy:return "heart.fill"
        case .curious:return "questionmark"
        case .sleepy:return "moon.stars.fill"
        case .calm:return "sparkle"
        }
    }
    var body:some View {
        let color=appearance.ink
        GeometryReader { geo in
            let side=min(geo.size.width,geo.size.height*0.78)
            ZStack{
                if !dim {
                    RadialGradient(colors:[color.opacity(0.13),Color.black],center:.center,startRadius:1,endRadius:side*0.68)
                    Circle().stroke(color.opacity(0.14),lineWidth:1).frame(width:side*0.93,height:side*0.93)
                    Circle().stroke(color.opacity(0.09),lineWidth:1).frame(width:side*1.1,height:side*1.1)
                }
                VStack(spacing:0){
                    Text(time,style:.time).monospacedDigit().foregroundStyle(dim ? Paint.muted:Paint.cream)
                        .font(.system(size:side*0.16,weight:.medium,design:.rounded))
                    ZStack {
                        Seed(talking:motion.mood == .curious,pixel:appearance.pixel,tint:color,
                             eyesClosed:motion.eyesClosed,joyful:motion.mood == .joy)
                            .frame(width:side*0.87,height:side*0.87)
                            .rotationEffect(.degrees(motion.tilt))
                            .scaleEffect(motion.pulse)
                            .offset(y:-motion.lift)
                        if !dim {
                            Image(systemName:icon)
                                .font(.system(size:side*0.105,weight:.bold))
                                .foregroundStyle(motion.mood == .joy ? Color.pink:Paint.warm)
                                .offset(x:side*0.35,y:side * -0.31-motion.lift*0.7)
                        }
                    }.frame(width:side,height:side*0.81)
                    if !dim {
                        Text(motion.activity.title(in:appearance))
                            .font(.system(size:side*0.108,weight:.medium,design:.rounded))
                            .foregroundStyle(color).lineLimit(1).minimumScaleFactor(0.66).padding(.horizontal,4)
                    }
                }
            }.frame(width:geo.size.width,height:geo.size.height)
                .opacity(dim ? 0.48:1)
                .accessibilityElement(children:.combine)
        }.background(Color.black)
    }
}
