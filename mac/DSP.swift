import Foundation
import CoreAudio
import AudioToolbox
import Accelerate
import Dispatch

struct CaptureError: Error, CustomStringConvertible {
    let operation: String; let status: OSStatus
    var description: String { "\(operation) failed (OSStatus \(status))" }
}
func check(_ status: OSStatus, _ name: String) throws {
    if status != noErr { throw CaptureError(operation: name, status: status) }
}
func log(_ message: String) { fputs(message + "\n", stderr) }
func db(_ x: Float) -> Float { 20 * log10(max(x, 0.000001)) }
let n = 4096
final class Ring {
    private var left = [Float](repeating: 0, count: n), right = [Float](repeating: 0, count: n)
    private var pcm=[Float](repeating:0,count:524288), used=0
    private var overflow = false
    private var pos = 0, filled = 0
    private let lock = NSLock()
    func consume(_ input: UnsafePointer<AudioBufferList>) {
        let buffers = UnsafeMutableAudioBufferListPointer(UnsafeMutablePointer(mutating: input))
        lock.lock(); defer { lock.unlock() }
        guard let first = buffers.first, let a = first.mData?.assumingMemoryBound(to: Float.self) else { return }
        if first.mNumberChannels == 2 {
            for i in 0..<(Int(first.mDataByteSize)/8) {
                left[pos] = a[2*i]; right[pos] = a[2*i+1]; if used+2 <= pcm.count { pcm[used]=left[pos]; pcm[used+1]=right[pos]; used+=2 } else { overflow=true }; pos = (pos+1)%n; filled = min(n,filled+1)
            }
        } else if buffers.count >= 2, let b = buffers[1].mData?.assumingMemoryBound(to: Float.self) {
            for i in 0..<(min(Int(first.mDataByteSize),Int(buffers[1].mDataByteSize))/4) {
                left[pos] = a[i]; right[pos] = b[i]; if used+2 <= pcm.count { pcm[used]=left[pos]; pcm[used+1]=right[pos]; used+=2 } else { overflow=true }; pos = (pos+1)%n; filled = min(n,filled+1)
            }
        }
    }
    func drain() throws -> Data {
        lock.lock(); defer { lock.unlock() }
        if overflow { throw Failure("音频缓冲溢出") }; let size=used*4; used=0
        return pcm.withUnsafeBytes { Data($0.prefix(size)) }
    }
    func snapshot() -> ([Float],[Float])? {
        lock.lock(); defer { lock.unlock() }
        guard filled == n else { return nil }
        return (Array(left[pos..<n])+Array(left[0..<pos]), Array(right[pos..<n])+Array(right[0..<pos]))
    }
}
final class Spectrum {
    let setup: FFTSetup
    let window: [Float]
    let scale: Float
    let rate: Double
    init(rate: Double) {
        self.rate = rate
        setup = vDSP_create_fftsetup(vDSP_Length(12), FFTRadix(kFFTRadix2))!
        let w = (0..<n).map { Float(0.5 - 0.5*cos(2*Double.pi*Double($0)/Double(n-1))) }
        window = w; scale = 2 / w.reduce(0,+)
    }
    deinit { vDSP_destroy_fftsetup(setup) }
    func bands(_ x: [Float]) -> [UInt8] {
        var real = zip(x,window).map(*), imag = [Float](repeating:0,count:n)
        real.withUnsafeMutableBufferPointer { rp in
            imag.withUnsafeMutableBufferPointer { ip in
                var split = DSPSplitComplex(realp: rp.baseAddress!, imagp: ip.baseAddress!)
                vDSP_fft_zip(setup, &split, 1, vDSP_Length(12), FFTDirection(FFT_FORWARD))
            }
        }
        let top = min(20000.0, rate/2)
        return (0..<64).map { k in
            let lo = 20*pow(top/20,Double(k)/64), hi = 20*pow(top/20,Double(k+1)/64)
            let low = min(n/2-1,max(1,Int(ceil(lo*Double(n)/rate))))
            let high = min(n/2-1,max(low,Int(ceil(hi*Double(n)/rate))-1))
            var peak: Float = 0
            for i in low...high { peak = max(peak,hypot(real[i],imag[i])*scale) }
            return UInt8(max(0,min(100,(db(peak)+100).rounded())))
        }
    }
}
func crc32(_ data: Data) -> UInt32 {
    var crc: UInt32 = 0xffffffff
    for b in data {
        crc ^= UInt32(b)
        for _ in 0..<8 { crc = (crc >> 1) ^ ((crc & 1) == 1 ? 0xedb88320 : 0) }
    }
    return crc ^ 0xffffffff
}
extension Data {
    mutating func put16(_ v: UInt16) { append(UInt8(truncatingIfNeeded:v)); append(UInt8(truncatingIfNeeded:v >> 8)) }
    mutating func put32(_ v: UInt32) { put16(UInt16(truncatingIfNeeded:v)); put16(UInt16(truncatingIfNeeded:v >> 16)) }
    mutating func putFloat(_ v: Float) { put32(v.bitPattern) }
}
func packet(_ l:[Float],_ r:[Float],_ spectrum:Spectrum,_ seq:UInt32) -> Data {
    var pl:Float=0, pr:Float=0, sl:Float=0, sr:Float=0, cross:Float=0
    for i in 0..<n { pl=max(pl,abs(l[i])); pr=max(pr,abs(r[i])); sl += l[i]*l[i]; sr += r[i]*r[i]; cross += l[i]*r[i] }
    let corr = sl*sr > 1e-20 ? max(-1,min(1,cross/sqrt(sl*sr))) : 0
    var payload=Data()
    for f in [db(pl),db(pr),db(sqrt(sl/Float(n))),db(sqrt(sr/Float(n))),corr,Float(spectrum.rate)] { payload.putFloat(f) }
    payload.append(contentsOf:spectrum.bands(l)); payload.append(contentsOf:spectrum.bands(r))
    for i in 0..<64 {
        let idx = n-64+i
        for x in [l[idx],r[idx]] {
            let v = Int16(max(-32767,min(32767,(x*32767).rounded())))
            payload.put16(UInt16(bitPattern:v))
        }
    }
    var frame=Data([65,77,84,82,1]); frame.put16(UInt16(payload.count)); frame.put32(seq); frame.append(payload); frame.put32(crc32(frame)); return frame
}
func capture(_ stream: Stream) throws {
    let desc = CATapDescription(stereoGlobalTapButExcludeProcesses: [])
    desc.name = "Audiometer DSP"; desc.isPrivate = true; desc.muteBehavior = .unmuted
    var tap:AudioObjectID=0
    try check(AudioHardwareCreateProcessTap(desc,&tap),"Create tap")
    defer { AudioHardwareDestroyProcessTap(tap) }
    var addr=AudioObjectPropertyAddress(mSelector:kAudioTapPropertyFormat,mScope:kAudioObjectPropertyScopeGlobal,mElement:kAudioObjectPropertyElementMain)
    var fmt=AudioStreamBasicDescription(), size=UInt32(MemoryLayout<AudioStreamBasicDescription>.size)
    try check(AudioObjectGetPropertyData(tap,&addr,0,nil,&size,&fmt),"Get format")
    guard fmt.mFormatID == kAudioFormatLinearPCM, fmt.mFormatFlags & kAudioFormatFlagIsFloat != 0, fmt.mBitsPerChannel == 32, fmt.mChannelsPerFrame == 2 else { throw CaptureError(operation:"Expected stereo Float32",status:-1) }
    let cfg:[String:Any]=[kAudioAggregateDeviceNameKey:"Audiometer DSP Aggregate",kAudioAggregateDeviceUIDKey:UUID().uuidString,kAudioAggregateDeviceIsPrivateKey:true,kAudioAggregateDeviceTapAutoStartKey:true,kAudioAggregateDeviceTapListKey:[[kAudioSubTapUIDKey:desc.uuid.uuidString,kAudioSubTapDriftCompensationKey:true]]]
    var aid:AudioObjectID=0
    try check(AudioHardwareCreateAggregateDevice(cfg as CFDictionary,&aid),"Create aggregate")
    defer { AudioHardwareDestroyAggregateDevice(aid) }
    let ring=Ring()
    var proc:AudioDeviceIOProcID?
    let queue=DispatchQueue(label:"audiometer.dsp.capture")
    try check(AudioDeviceCreateIOProcIDWithBlock(&proc,aid,queue) { _,input,_,_,_ in ring.consume(input) },"Create IOProc")
    guard let proc else { throw CaptureError(operation:"Missing IOProc",status:-1) }
    defer { AudioDeviceDestroyIOProcID(aid,proc) }
    try check(AudioDeviceStart(aid,proc),"Start capture")
    defer { AudioDeviceStop(aid,proc) }
    try stream.send(rate:fmt.mSampleRate, ring:ring)
}
