import AppKit
import Foundation

func ink(_ r:Int,_ g:Int,_ b:Int,_ a:CGFloat=1)->NSColor {
    NSColor(srgbRed:CGFloat(r)/255,green:CGFloat(g)/255,blue:CGFloat(b)/255,alpha:a)
}
let folder=URL(fileURLWithPath:"GunZ.iconset")
try FileManager.default.createDirectory(at:folder,withIntermediateDirectories:true)
for size in [16,32,128,256,512] {
    for scale in [1,2] {
        let n=size*scale
        let image=NSBitmapImageRep(bitmapDataPlanes:nil,pixelsWide:n,pixelsHigh:n,bitsPerSample:8,samplesPerPixel:4,hasAlpha:true,isPlanar:false,colorSpaceName:.deviceRGB,bytesPerRow:0,bitsPerPixel:0)!
        let graphics=NSGraphicsContext(bitmapImageRep:image)!
        NSGraphicsContext.saveGraphicsState()
        NSGraphicsContext.current=graphics
        let ctx=graphics.cgContext
        ctx.scaleBy(x:CGFloat(n)/1024,y:CGFloat(n)/1024)
        let base=NSBezierPath(roundedRect:NSRect(x:80,y:80,width:864,height:864),xRadius:192,yRadius:192)
        NSGraphicsContext.saveGraphicsState()
        let shadow=NSShadow()
        shadow.shadowOffset=NSSize(width:0,height:-16);shadow.shadowBlurRadius=24;shadow.shadowColor=ink(0,0,0,0.44);shadow.set()
        ink(12,21,32).setFill();base.fill()
        NSGraphicsContext.restoreGraphicsState()
        NSGradient(colors:[ink(36,56,81),ink(15,27,42),ink(6,11,19)])!.draw(in:base,angle:-75)
        ink(162,199,231,0.45).setStroke();base.lineWidth=7;base.stroke()
        func polygon(_ points:[(Int,Int)])->NSBezierPath {
            let path=NSBezierPath()
            for (i,p) in points.enumerated() {
                let v=NSPoint(x:p.0,y:p.1)
                if i==0 {path.move(to:v)} else {path.line(to:v)}
            }
            path.close()
            return path
        }
        let orange=ink(255,104,43)
        let ring=NSBezierPath()
        for a in [0,90,180,270] {
            ring.appendArc(withCenter:NSPoint(x:512,y:512),radius:321,startAngle:CGFloat(a+11),endAngle:CGFloat(a+79))
            ring.move(to:NSPoint(x:512,y:512))
        }
        ink(129,175,207,0.35).setStroke()
        for a in [0,90,180,270] {
            let arc=NSBezierPath()
            arc.appendArc(withCenter:NSPoint(x:512,y:512),radius:326,startAngle:CGFloat(a+9),endAngle:CGFloat(a+81))
            arc.lineWidth=11;arc.stroke()
        }
        for a in [0,90,180,270] {
            ctx.saveGState();ctx.translateBy(x:512,y:512);ctx.rotate(by:CGFloat(a)*CGFloat.pi/180)
            orange.setFill();polygon([(295,-12),(375,-12),(375,12),(295,12)]).fill();ctx.restoreGState()
        }
        let z=polygon([(297,720),(788,720),(767,651),(442,390),(736,390),(701,303),(223,303),(245,375),(565,632),(265,632)])
        NSGradient(colors:[ink(255,255,255),ink(210,223,236),ink(145,176,207)])!.draw(in:z,angle:-90)
        orange.setFill()
        polygon([(286,460),(697,576),(734,596),(366,483)]).fill()
        NSGraphicsContext.restoreGraphicsState()
        let file="icon_\(size)x\(size)"+(scale==1 ? "":"@2x")+".png"
        try image.representation(using:.png,properties:[:])!.write(to:folder.appendingPathComponent(file))
    }
}
