import SwiftUI
import RealityKit
import Combine
#if os(iOS)
import ARKit
import AVFoundation
#endif

/// Both the tabletop and camera share this scene. The camera is created
/// only after a deliberate user action and a successful permission request.
@MainActor final class Stage:ObservableObject {
    @Published var tip=""
    @Published private(set) var augmented=false
    @Published var pending=false
    private var request:UUID?
    private weak var view:ARView?
    private var tick:Cancellable?
    private var anchor:AnchorEntity?
    private var baseline:Float=0
    private var startScale:Float=1
    let model:Sculpture
    init(_ style:Appearance){model=Sculpture(style)}
    var supported:Bool {
        #if os(iOS)
        return ARWorldTrackingConfiguration.isSupported
        #else
        return false
        #endif
    }
    func camera() {
        #if os(iOS)
        guard supported,!pending else {return}
        let nonce=UUID()
        request=nonce;pending=true
        Task { [weak self] in
            let granted=await AVCaptureDevice.requestAccess(for:.video)
            guard let self,request==nonce else {return}
            pending=false
            if !granted {tip="Per obrir la realitat augmentada, permet la càmera als ajustos de la Mica.";return}
            augmented=true
            tip="Mou l’iPhone suaument. Toca una superfície plana per posar-hi la Mica."
        }
        #endif
    }
    func leaveCamera(){
        request=nil;pending=false
        #if os(iOS)
        if augmented {view?.session.pause()}
        #endif
        augmented=false;tip=""
    }
    func connect(_ surface:ARView,usingCamera:Bool){
        if let old=view {detach(old)}
        view=surface
        model.bearing=0;model.size=1;model.yaw=0;baseline=0;startScale=1
        #if os(iOS)
        if usingCamera {
            let config=ARWorldTrackingConfiguration()
            config.planeDetection=[.horizontal]
            config.environmentTexturing = .automatic
            config.providesAudioData=false
            surface.session.run(config,options:[.resetTracking,.removeExistingAnchors])
        } else {studio(surface)}
        #else
        studio(surface)
        #endif
        tick=surface.scene.subscribe(to:SceneEvents.Update.self) { [weak self] event in
            self?.model.advance(Float(event.deltaTime))
        }
    }
    private func studio(_ surface:ARView) {
        surface.environment.background = .color(StageColor(red:0.056,green:0.094,blue:0.11,alpha:1))
        let base=AnchorEntity(world:SIMD3<Float>.zero)
        let camera=PerspectiveCamera()
        camera.camera.fieldOfViewInDegrees=42
        base.addChild(camera)
        camera.look(at:[0,0.07,0],from:[0.065,0.103,0.30],relativeTo:base)
        let sun=DirectionalLight()
        sun.light.intensity=1500
        base.addChild(sun)
        sun.look(at:[0,0,0],from:[-0.7,1.5,1.6],relativeTo:base)
        // The small plinth gives a visible ground plane in preview mode.
        let disc=ModelEntity(mesh:.generateBox(size:[0.185,0.004,0.131],cornerRadius:0.0015),
            materials:[SimpleMaterial(color:StageColor(red:0.10,green:0.23,blue:0.23,alpha:1),roughness:0.8,isMetallic:false)])
        disc.position.y = -0.002
        base.addChild(disc)
        base.addChild(model.placement)
        surface.scene.addAnchor(base)
        anchor=base
    }
    func detach(_ previous:ARView) {
        guard previous===view else {return}
        #if os(iOS)
        if previous.cameraMode == .ar {previous.session.pause()}
        #endif
        tick?.cancel();tick=nil
        model.placement.removeFromParent()
        if let anchor {previous.scene.removeAnchor(anchor)}
        anchor=nil
        view=nil
    }
    func tap(_ point:CGPoint){
        #if os(iOS)
        if augmented,let view {
            guard let hit=view.raycast(from:point,allowing:.estimatedPlane,alignment:.horizontal).first else {
                tip="Encara no veig cap superfície. Prova-ho amb més llum.";return
            }
            let column=hit.worldTransform.columns.3
            let position=SIMD3<Float>(column.x,column.y,column.z)
            let delta=view.cameraTransform.translation-position
            guard (0.2...2.8).contains(simd_length(delta)) else {tip="Tria un punt entre 20 cm i 2,8 m.";return}
            model.placement.removeFromParent()
            if let anchor {view.scene.removeAnchor(anchor)}
            let target=AnchorEntity(world:position)
            model.bearing=atan2(delta.x,delta.z)
            target.addChild(model.placement)
            view.scene.addAnchor(target)
            anchor=target
            tip="Pessiga per canviar la mida. Arrossega per girar-la."
        }
        #endif
        model.stroke()
    }
    func spin(_ amount:CGFloat){model.yaw=baseline+Float(amount)*0.012}
    func endSpin(){baseline=model.yaw.truncatingRemainder(dividingBy:2*Float.pi);model.stroke()}
    func zoom(_ factor:CGFloat){model.size=max(0.55,min(2.4,startScale*Float(factor)))}
    func endZoom(){startScale=model.size}
}

struct StageSurface {
    let owner:Stage
    let camera:Bool
    let mode:Sculpture.Mode
    let reduced:Bool
    @MainActor func makeCoordinator()->Stage {owner}
    @MainActor func update(){
        owner.model.mode=mode
        owner.model.reduceMotion=reduced
    }
}
#if os(macOS)
extension StageSurface:NSViewRepresentable {
    func makeNSView(context:Context)->ARView {
        let surface=ARView(frame:.zero)
        owner.connect(surface,usingCamera:false)
        return surface
    }
    func updateNSView(_ surface:ARView,context:Context){update()}
    static func dismantleNSView(_ previous:ARView,coordinator:Stage){coordinator.detach(previous)}
}
#else
extension StageSurface:UIViewRepresentable {
    func makeUIView(context:Context)->ARView {
        let surface=ARView(frame:.zero,cameraMode:camera ? .ar:.nonAR,automaticallyConfigureSession:false)
        owner.connect(surface,usingCamera:camera)
        return surface
    }
    func updateUIView(_ surface:ARView,context:Context){update()}
    static func dismantleUIView(_ previous:ARView,coordinator:Stage){coordinator.detach(previous)}
}
#endif
