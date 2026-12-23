import AppKit
let out=URL(fileURLWithPath:"build/Audiometer.iconset")
try FileManager.default.createDirectory(at:out,withIntermediateDirectories:true)
for base in [16,32,128,256,512] {
 for scale in [1,2] {
    let dim=base*scale
    let bmp=NSBitmapImageRep(bitmapDataPlanes:nil,pixelsWide:dim,pixelsHigh:dim,bitsPerSample:8,samplesPerPixel:4,hasAlpha:true,isPlanar:false,colorSpaceName:.deviceRGB,bytesPerRow:0,bitsPerPixel:0)!
    let ctx=NSGraphicsContext(bitmapImageRep:bmp)!
    NSGraphicsContext.current=ctx
    let unit=CGFloat(dim)/100
    ctx.cgContext.scaleBy(x:unit,y:unit)
    let bg=NSBezierPath(roundedRect:NSRect(x:5,y:5,width:90,height:90),xRadius:21,yRadius:21)
    NSGradient(starting:NSColor(calibratedWhite:0.19,alpha:1),ending:NSColor(calibratedWhite:0.035,alpha:1))!.draw(in:bg,angle:-90)
    for i in 0..<33 {
        let c=NSBezierPath()
        let angle=CGFloat(225)-CGFloat(i)*8.4
        c.appendArc(withCenter:NSPoint(x:50,y:48),radius:32,startAngle:angle,endAngle:angle-6,clockwise:true)
        c.lineWidth=6
        (i>29 ? NSColor.systemRed : i>24 ? NSColor.systemYellow : NSColor(srgbRed:0.54,green:0.98,blue:0.31,alpha:1)).setStroke()
        c.stroke()
    }
    NSColor.white.setFill()
    for (i,h) in [11,25,40,20,12].enumerated() {
        NSBezierPath(roundedRect:NSRect(x:31+i*8,y:48-h/2,width:5,height:h),xRadius:2,yRadius:2).fill()
    }
    ctx.flushGraphics()
    let filename="icon_\(base)x\(base)"+(scale==2 ? "@2x":"")+".png"
    try bmp.representation(using:.png,properties:[:])!.write(to:out.appendingPathComponent(filename))
 }
}
func sized(_ tag:String, _ d:Data) -> Data {
    var x=UInt32(d.count+8).bigEndian
    return Data(tag.utf8)+Data(bytes:&x,count:4)+d
}
var payload=Data()
for (tag,suffix) in [("icp4","16x16"),("ic11","16x16@2x"),("icp5","32x32"),("ic12","32x32@2x"),("ic07","128x128"),("ic13","128x128@2x"),("ic08","256x256"),("ic14","256x256@2x"),("ic09","512x512"),("ic10","512x512@2x")] {
    payload.append(sized(tag,try Data(contentsOf:out.appendingPathComponent("icon_\(suffix).png"))))
}
let url=URL(fileURLWithPath:"build/Audiometer.app/Contents/Resources/Audiometer.icns")
try sized("icns",payload).write(to:url)
guard let image=NSImage(contentsOf:url),image.isValid else {fatalError("Invalid icon")}
