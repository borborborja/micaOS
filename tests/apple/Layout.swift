import AppKit
import SwiftUI

@main @MainActor struct Layout {
    static func main() throws {
        NSApplication.shared.setActivationPolicy(.prohibited)
        NSApplication.shared.appearance=NSAppearance(named:.darkAqua)
        let temporary=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        defer { try? FileManager.default.removeItem(at:temporary) }
        let store=Pocket(directory:temporary)
        let paths=FileManager.default.currentDirectoryPath
        for (page,name) in ["home","chat","notes","calendar","settings"].enumerated() {
            store.tab=page
            if page==2 {store.importFile(URL(fileURLWithPath:paths+"/build/test.ogg"));store.selected=nil}
            let width:CGFloat=page==0 ? 920:410
            let rect=NSRect(x:0,y:0,width:width,height:820)
            let surface=NSHostingView(rootView:PocketView(store:store).frame(width:width,height:820))
            let window=NSWindow(contentRect:rect,styleMask:[.borderless],backing:.buffered,defer:false)
            window.contentView=surface
            window.isReleasedWhenClosed=false
            window.appearance=NSAppearance(named:.darkAqua)
            surface.layoutSubtreeIfNeeded()
            RunLoop.main.run(until:Date().addingTimeInterval(0.13))
            guard let bitmap=surface.bitmapImageRepForCachingDisplay(in:rect) else {fatalError("Bitmap")}
            surface.cacheDisplay(in:rect,to:bitmap)
            let data=bitmap.representation(using:.png,properties:[:])!
            try data.write(to:URL(fileURLWithPath:paths+"/build/previews/apple-"+name+".png"))
            window.close()
        }
        let icon=ZStack {
            LinearGradient(colors:[Paint.card,Paint.base],startPoint:.topLeading,endPoint:.bottomTrailing)
            Seed().frame(width:944,height:944)
        }.frame(width:1024,height:1024)
        let renderer=ImageRenderer(content:icon)
        renderer.isOpaque=true
        let image=NSBitmapImageRep(cgImage:renderer.cgImage!)
        try image.representation(using:.png,properties:[:])!.write(to:URL(fileURLWithPath:paths+"/build/apple/Icon.png"))
        print("Five app screens and the app icon rendered.")
    }
}
