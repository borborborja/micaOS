// An original miniature built with real geometry and named, articulated parts.
// Each tile is 5.5 mm. The origin remains on the table at the soles of the feet.
import RealityKit
import Foundation
import simd
#if os(macOS)
import AppKit
typealias StageColor=NSColor
#else
import UIKit
typealias StageColor=UIColor
#endif

@MainActor final class Sculpture {
    enum Mode:Equatable {case resting,listening,thinking,talking}
    static let tile:Float=0.0055
    static let up=SIMD3<Float>(0,1,0),front=SIMD3<Float>(0,0,1)
    let placement=Entity(),body=Entity(),leaf=Entity(),leftArm=Entity(),rightArm=Entity()
    let leftEye=Entity(),rightEye=Entity(),smile=Entity(),openMouth=Entity(),meter=Entity()
    private let tint:StageColor
    private let ink=StageColor(red:0.034,green:0.080,blue:0.098,alpha:1)
    private let cream=StageColor(red:1,green:0.973,blue:0.899,alpha:1)
    private let shadow=StageColor(red:0.13,green:0.33,blue:0.32,alpha:1)
    private let cheek=StageColor(red:1,green:0.54,blue:0.56,alpha:1)
    private let pixel:Bool
    private var meshes=[SIMD4<Float>:MeshResource]()
    private var elapsed:Float=0,stroked:Float = -10
    var mode:Mode = .resting
    var bearing:Float=0
    var yaw:Float=0
    var size:Float=1
    var reduceMotion=false
    init(_ style:Appearance) {
        let palette:[(CGFloat,CGFloat,CGFloat)]=[(0.40,0.96,0.77),(1,0.65,0.35),(0.52,0.76,1),(1,0.47,0.54),(0.75,0.64,1)]
        let (r,g,b)=palette[palette.indices.contains(style.color) ? style.color:0]
        tint=StageColor(red:r,green:g,blue:b,alpha:1)
        pixel=style.pixel
        make()
        advance(0)
    }
    private func joint(_ entity:Entity,_ label:String,_ parent:Entity,_ x:Float,_ y:Float,_ z:Float) {
        entity.name=label
        entity.position=SIMD3<Float>(x,y,z)*Self.tile
        parent.addChild(entity)
    }
    @discardableResult private func block(_ parent:Entity,_ x:Float,_ y:Float,_ z:Float,
                   _ w:Float,_ h:Float,_ d:Float,_ color:StageColor,_ light:Bool=false,_ rounded:Float=0.12)->ModelEntity {
        let r=min(rounded,0.475*min(w,h,d))
        let key=SIMD4<Float>(w,h,d,r)
        let mesh=meshes[key] ?? MeshResource.generateBox(size:SIMD3<Float>(w,h,d)*Self.tile,cornerRadius:r*Self.tile)
        meshes[key]=mesh
        let paint:any RealityKit.Material
        if light {paint=UnlitMaterial(color:color)}
        else {paint=SimpleMaterial(color:color,roughness:0.65,isMetallic:false)}
        let tile=ModelEntity(mesh:mesh,materials:[paint])
        tile.position=SIMD3<Float>(x,y,z)*Self.tile
        parent.addChild(tile)
        return tile
    }
    private func shell(_ z:Float,_ w:Float,_ h:Float,_ d:Float,_ color:StageColor) {
        if !pixel,#available(macOS 15.0,iOS 18.0,*) {
            let resource=MeshResource.generateBox(size:SIMD3<Float>(w,h,d)*Self.tile,
                                   majorCornerRadius:0.39*h*Self.tile,minorCornerRadius:min(d*0.4,1.3)*Self.tile)
            let tile=ModelEntity(mesh:resource,materials:[SimpleMaterial(color:color,roughness:0.64,isMetallic:false)])
            tile.position=[0,0,z*Self.tile]
            body.addChild(tile)
            return
        }
        block(body,0,0,z,w,h-6,d,color,false,0.08)
        for side:Float in [-1,1] {
            block(body,0,side*(h/2-2),z,w-2,2,d,color,false,0.08)
            block(body,0,side*(h/2-0.5),z,w-6,1,d,color,false,0.08)
        }
    }
    private func make() {
        placement.name="Mica"
        joint(body,"Cos",placement,0,12,0)
        joint(leaf,"Brot",body,0,7.8,0)
        block(leaf,0,1.35,0,1.6,3,1.6,shadow)
        block(leaf,-2.2,2.1,0,4.2,1.8,2,tint,false,0.43)
        block(leaf,1.8,2.7,0,3.8,2,2.1,tint,false,0.35)
        block(leaf,4.1,4,0,3.5,2,2.1,tint,false,0.35)
        block(leaf,4.3,4.5,1.07,1.5,0.6,0.3,cream,true)
        // The stepped visor and its rim are different depths all around.
        shell(-0.75,26,16,9,tint)
        shell(4,24,14,1.4,cream)
        shell(4.78,22.4,12.6,1.1,tint)
        shell(5.33,20.6,11,0.85,ink)
        shell(-5.3,21,12,1.6,shadow)
        for j in -2...2 {block(body,Float(j)*1.8,0,-6.25,0.8,3,0.5,ink)}
        block(body,-4,4.25,5.8,6,0.65,0.18,shadow)
        block(body,-7.2,3.5,5.8,1.1,0.9,0.18,shadow)
        block(body,0,-8,0,14,4.5,8,shadow,false,0.8)
        block(body,0,-8,0.62,13,4,7.8,ink,false,0.9)
        joint(meter,"Veu",body,0,-8.7,4.6)
        for i in -2...2 {block(meter,Float(i)*1.4,0,0,0.65,Float(3-abs(i))*0.6,0.4,tint,true)}
        for side:Float in [-1,1] {
            let arm=side<0 ? leftArm:rightArm
            joint(arm,side<0 ? "Braç E":"Braç D",body,11.4*side,-4,0)
            block(arm,side*0.7,-1,0,2.6,3.1,4.5,shadow,false,0.5)
            block(arm,side*1.65,-2.1,0.5,3.7,4,5.3,tint,false,pixel ? 0.45:1.6)
            block(arm,side*1.65,-1.3,3.2,1.6,1.2,0.3,cream)
            block(placement,5*side,1.3,0.55,4,2.6,7.2,tint,false,0.65)
            let eye=side<0 ? leftEye:rightEye
            joint(eye,side<0 ? "Ull E":"Ull D",body,5*side,1,5.97)
            block(eye,0,0,0,2.15,3.9,0.52,tint,true)
            block(eye,-0.38,1.12,0.27,0.95,0.95,0.2,cream,true)
            block(body,6*side,-2.1,5.99,2.35,0.9,0.35,cheek,true)
        }
        joint(smile,"Somriure",body,0,-1.35,6.1)
        for side:Float in [-1,1] {block(smile,side*1.5,0.5,0,1,1,0.38,tint,true)}
        block(smile,0,-0.5,0,2,1,0.38,tint,true)
        joint(openMouth,"Boca",body,0,-1.6,6.1)
        block(openMouth,0,0,0,2.2,2.8,0.5,tint,true)
        block(openMouth,0,-0.8,0.32,1.5,0.7,0.25,cream,true)
    }
    func stroke(){stroked=elapsed}
    func advance(_ dt:Float) {
        elapsed+=min(0.1,max(0,dt))
        let t=reduceMotion ? Float.zero:elapsed
        let pet=reduceMotion ? 0:exp(-2.2*(elapsed-stroked))
        let talking=mode == .talking
        let focused=mode == .listening
        let waiting=mode == .thinking
        let tilt=sin(t*1.4)*0.024+pet*0.23*sin(12*t)
        placement.orientation=simd_quatf(angle:bearing+yaw,axis:Self.up)
        placement.scale=SIMD3<Float>(repeating:min(2.4,max(0.55,size)))
        body.position.y=Self.tile*(12+0.20*sin(t*2.7)+pet*1.7)
        body.orientation=simd_quatf(angle:tilt,axis:Self.front)*simd_quatf(angle:focused ? 0.14:0,axis:[1,0,0])
        leaf.orientation=simd_quatf(angle:sin(t*3.1)*0.12+pet*0.46,axis:Self.front)
        let swing=0.24+sin(2.5*t)*0.16+(focused ? 0.82:0)
        leftArm.orientation=simd_quatf(angle:-swing,axis:Self.front)
        rightArm.orientation=simd_quatf(angle:swing+pet*1.9,axis:Self.front)
        let blink=t.truncatingRemainder(dividingBy:3.85)>3.71
        for eye in [leftEye,rightEye] {
            eye.scale.y=blink ? 0.18 : focused ? 1.16 : (1-pet*0.62)
            eye.position.x=Self.tile*((eye===leftEye ? -5:5)+(waiting ? sin(t*4)*1.3:sin(t)*0.32))
            eye.position.y=Self.tile*(waiting ? 2:1)
        }
        smile.isEnabled = !talking && !waiting
        openMouth.isEnabled = !smile.isEnabled
        openMouth.scale.y=talking ? 0.66+0.33*sin(t*17):0.34
        meter.scale.y=talking || focused ? 0.9+0.47*sin(t*16):0.7
    }
}
