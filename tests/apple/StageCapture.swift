// Native RealityKit model tests. This uses a non-AR camera on macOS only.
import AppKit
import RealityKit
import Foundation

@MainActor @main struct StageCapture {
    static func main() throws {
        NSApplication.shared.setActivationPolicy(.prohibited)
        let bounds=NSRect(x:0,y:0,width:580,height:500)
        let window=NSWindow(contentRect:bounds,styleMask:[.borderless],backing:.buffered,defer:false)
        window.isReleasedWhenClosed=false
        let view=ARView(frame:bounds)
        window.contentView=view
        for index in 0...1 {
            let scene=Stage(Appearance(pixel:index==0,color:index==0 ? 0:3))
            scene.connect(view,usingCamera:false)
            let model=scene.model
            precondition(!scene.augmented && !scene.supported && view.scene.anchors.count==1)
            precondition(model.placement.findEntity(named:"Brot")===model.leaf)
            let start=model.placement.visualBounds(relativeTo:model.placement)
            precondition(start.extents.x>0.14 && start.extents.y>0.12 && abs(start.min.y)<0.001)
            scene.tap(.zero)
            model.mode = .talking
            model.advance(0.06)
            precondition(!model.smile.isEnabled && model.openMouth.isEnabled)
            scene.spin(20);scene.endSpin()
            scene.zoom(8);scene.endZoom()
            precondition(model.size==2.4 && model.yaw>0.1)
            model.size=1;model.yaw=index==0 ? -0.02:0.52
            if index==0 {model.mode = .resting}
            for _ in 0..<90 {model.advance(1/50)}
            if CommandLine.arguments.contains("--render") {
                view.layoutSubtreeIfNeeded()
                RunLoop.main.run(until:Date().addingTimeInterval(1))
                var bytes:Data?
                let until=Date().addingTimeInterval(10)
                view.snapshot(saveToHDR:false) {image in
                    guard let image,let tiff=image.tiffRepresentation else {return}
                    bytes=NSBitmapImageRep(data:tiff)?.representation(using:.png,properties:[:])
                }
                while bytes==nil && Date()<until { RunLoop.main.run(until:Date().addingTimeInterval(0.05)) }
                guard let bytes else {throw PocketError("RealityKit no ha retornat cap imatge.")}
                let target=URL(fileURLWithPath:"build/previews/scene-\(index).png")
                try bytes.write(to:target)
            }
            scene.detach(view)
            precondition(view.scene.anchors.isEmpty && model.placement.parent==nil)
        }
        window.close()
        print("RealityKit · two real 3D models, bounds, attachment, gestures, mouth, camera-free preview OK")
    }
}
