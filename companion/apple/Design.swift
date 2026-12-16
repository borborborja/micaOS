import SwiftUI

enum Paint {
    static let base=Color(red:0.035,green:0.047,blue:0.051)
    static let rail=Color(red:0.060,green:0.080,blue:0.086)
    static let card=Color(red:0.106,green:0.132,blue:0.141)
    static let raised=Color(red:0.18,green:0.212,blue:0.221)
    static let mint=Color(red:0.545,green:0.922,blue:0.8)
    static let warm=Color(red:1,green:0.71,blue:0.49)
    static let lavender=Color(red:0.79,green:0.72,blue:1)
    static let muted=Color(red:0.67,green:0.72,blue:0.74)
    static let cream=Color(red:0.99,green:0.97,blue:0.93)
}
// The watch character in scalable, native SwiftUI drawing commands.
struct Seed:View {
    var talking=false
    var pixel=true
    var tint:Color=Paint.mint
    var body:some View {
        Canvas { g,bounds in
            let k=min(bounds.width,bounds.height)/240
            g.translateBy(x:bounds.width/2,y:bounds.height/2)
            g.scaleBy(x:k,y:k)
            let ink=Color(red:0.05,green:0.09,blue:0.12)
            let shadow=Color(red:0.29,green:0.52,blue:0.46)
            func box(_ x:CGFloat,_ y:CGFloat,_ w:CGFloat,_ h:CGFloat,_ r:CGFloat,_ color:Color) {
                let rect=CGRect(x:x-w/2,y:y-h/2,width:w,height:h)
                g.fill(Path(roundedRect:rect,cornerRadius:r),with:.color(color))
            }
            if pixel {
                func tile(_ a:CGFloat,_ b:CGFloat,_ w:CGFloat,_ h:CGFloat,_ c:Color) {
                    box((a+w/2)*7,(b+h/2)*7,w*7,h*7,0,c)
                }
                func shell(_ x:CGFloat,_ y:CGFloat,_ w:CGFloat,_ h:CGFloat,_ c:Color) {
                    tile(x+3,y,w-6,h,c);tile(x+1,y+1,w-2,h-2,c);tile(x,y+3,w,h-6,c)
                }
                tile(-1,-10,2,4,shadow);tile(-5,-11,4,2,tint);tile(0,-11,4,2,tint)
                tile(2,-12,4,2,tint);tile(3,-12,2,1,Paint.cream)
                tile(-7,6,14,4,shadow);tile(-6,7,12,3,ink)
                for side:CGFloat in [-1,1] {
                    let x:CGFloat=side<0 ? -15:11
                    tile(x,5+side,4,3,shadow);tile(x,4+side,4,3,tint)
                    tile(x+1,3+side,2,2,Paint.cream);tile(side<0 ? -7:4,9,3,2,tint)
                    tile(side*2-1,9,1,1,tint)
                }
                tile(-1,8,1,2,tint)
                shell(-13,-8,26,16,shadow);shell(-13,-8,26,15,tint)
                shell(-12,-8,24,14,Paint.cream);shell(-11,-7,22,13,tint);shell(-10,-6,20,11,ink)
                tile(-7,-6,5,1,Color.white.opacity(0.17));tile(-8,-5,2,1,Color.white.opacity(0.17))
                for side:CGFloat in [-1,1] {
                    tile(side*5-1,-3,2,4,tint);tile(side*5-1,-3,1,1,Paint.cream)
                    tile(side*6-1,1,2,1,Color(red:1,green:0.61,blue:0.65))
                }
                if talking {tile(-1,0,2,3,tint)}
                else {tile(-2,0,1,1,tint);tile(1,0,1,1,tint);tile(-1,1,2,1,tint)}
                box(-113,-38,10,3,0,Paint.warm);box(-113,-38,3,10,0,Paint.warm)
                box(109,-24,8,3,0,tint);box(109,-24,3,8,0,tint)
                return
            }
            box(0,-62,9,38,4,shadow)
            var leaf=Path()
            leaf.move(to:CGPoint(x:1,y:-65))
            leaf.addQuadCurve(to:CGPoint(x:31,y:-92),control:CGPoint(x:3,y:-93))
            leaf.addQuadCurve(to:CGPoint(x:1,y:-65),control:CGPoint(x:32,y:-70))
            g.fill(leaf,with:.color(tint))
            box(0,51,119,70,34,shadow)
            box(0,47,117,69,32,tint)
            box(0,65,41,23,11,ink)
            for x in [-8,0,8] {box(CGFloat(x),65,4,x==0 ? 13:8,2,tint)}
            for side:CGFloat in [-1,1] {
                box(side*86,44,27,42,14,shadow)
                box(side*86,40,27,42,14,tint)
            }
            box(0,8,178,118,52,shadow)
            box(0,3,179,116,52,tint)
            box(-3,0,169,106,49,Paint.cream)
            box(0,3,157,94,44,ink)
            for side:CGFloat in [-1,1] {
                box(side*33,-2,16,30,8,tint)
                box(side*33-1,-10,7,9,4,Paint.cream)
                box(side*43,20,16,6,3,Color(red:1,green:0.64,blue:0.63))
            }
            if talking { box(0,16,16,15,8,tint) }
            else {
                var smile=Path()
                smile.move(to:CGPoint(x:-8,y:13))
                smile.addQuadCurve(to:CGPoint(x:8,y:13),control:CGPoint(x:0,y:24))
                g.stroke(smile,with:.color(tint),style:StrokeStyle(lineWidth:4,lineCap:.round))
            }
            box(-96,-43,14,4,2,Paint.warm);box(-96,-43,4,14,2,Paint.warm)
            box(96,-23,10,3,2,tint);box(96,-23,3,10,2,tint)
            box(83,-57,8,8,4,Paint.warm)
        }.aspectRatio(1,contentMode:.fit).accessibilityLabel("Mica")
    }
}
struct SectionPanel<Contents:View>:View {
    let title:String
    var hint:String
    @ViewBuilder var contents:()->Contents
    init(_ title:String,_ hint:String="",@ViewBuilder contents:@escaping ()->Contents) {
        self.title=title
        self.hint=hint
        self.contents=contents
    }
    var body:some View {
        VStack(alignment:.leading,spacing:13) {
            if !title.isEmpty { Text(title).font(.system(.title3,design:.rounded,weight:.semibold)) }
            if !hint.isEmpty { Text(hint).font(.callout).foregroundStyle(Paint.muted).fixedSize(horizontal:false,vertical:true) }
            contents()
        }
        .frame(maxWidth:.infinity,alignment:.leading)
        .padding(19).background(Paint.card,in:RoundedRectangle(cornerRadius:23))
    }
}
struct PocketButton:ButtonStyle {
    var color:Color=Paint.mint
    var bright=true
    @Environment(\.isEnabled) private var enabled
    func makeBody(configuration:Configuration)->some View {
        configuration.label.font(.system(.body,design:.rounded,weight:.semibold))
            .frame(maxWidth:.infinity,minHeight:44)
            .foregroundStyle(bright ? Paint.base:color)
            .background(bright ? color:Paint.raised,in:Capsule())
            .opacity(enabled ? (configuration.isPressed ? 0.72:1):0.43)
    }
}
struct EntryField:ViewModifier {
    func body(content:Content)->some View {
        content.textFieldStyle(.plain).padding(12)
            .background(Paint.base.opacity(0.7),in:RoundedRectangle(cornerRadius:14))
    }
}
extension View {
    func entry()->some View {modifier(EntryField())}
}
struct NavigationStrip:View {
    @Binding var pane:Int
    let wide:Bool
    let titles=["Mica","Xat","Notes","Dia","Ajustos"]
    let icons=["applewatch","bubble.left.and.bubble.right","waveform","calendar","slider.horizontal.3"]
    var body:some View {
        let layout=wide ? AnyLayout(VStackLayout(alignment:.leading,spacing:5)):AnyLayout(HStackLayout(spacing:3))
        layout {
            ForEach(0..<5,id:\.self) { i in
                Button { pane=i } label:{
                    let stack=wide ? AnyLayout(HStackLayout(spacing:12)) : AnyLayout(VStackLayout(spacing:5))
                    stack {
                        Image(systemName:icons[i]).font(.system(size:wide ? 17:18,weight:.medium)).frame(width:24,height:22)
                        Text(titles[i]).font(.system(size:wide ? 15:11,weight:.medium,design:.rounded))
                    }
                    .frame(maxWidth:.infinity,minHeight:wide ? 44:56,alignment:wide ? .leading:.center)
                    .padding(.horizontal,wide ? 15:0)
                    .background(pane==i ? Paint.mint.opacity(0.14):Color.clear,in:RoundedRectangle(cornerRadius:17))
                    .foregroundStyle(pane==i ? Paint.mint:Paint.muted)
                    .contentShape(Rectangle())
                }.buttonStyle(.plain)
            }
        }
    }
}
