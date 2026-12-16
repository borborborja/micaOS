import SwiftUI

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
