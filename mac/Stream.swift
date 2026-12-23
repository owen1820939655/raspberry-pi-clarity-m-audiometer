import CoreAudio
import Foundation
import Darwin

struct Failure: Error, CustomStringConvertible {
    var description: String
    init(_ s:String){description=s}
}
func clockNS()->UInt64 { DispatchTime.now().uptimeNanoseconds }
func writeAll(_ fd:Int32,_ data:Data,_ error:String) throws {
    let limit=clockNS()+300_000_000
    try data.withUnsafeBytes { buf in
        var idx=0
        while idx<buf.count {
            let count=Darwin.write(fd,buf.baseAddress!+idx,buf.count-idx)
            if count>0 {idx+=count; continue}
            guard count<0, [EAGAIN,EINTR].contains(errno),clockNS()<limit else {throw Failure(error)}
            usleep(1500)
        }
    }
}

final class Loudness {
    let proc=Process(), input=Pipe(), output=Pipe()
    private var pending=Data(), fields=[String:Float]()
    private(set) var values:[Float]=[-120,-120,-120,0,-120]
    private var lastUpdate=clockNS()
    init(rate:Int) throws {
        guard let path=["/opt/homebrew/bin/ffmpeg","/usr/local/bin/ffmpeg"].first(where:FileManager.default.isExecutableFile) else {throw Failure("找不到 FFmpeg")}
        proc.executableURL=URL(fileURLWithPath:path)
        proc.arguments=["-nostdin","-loglevel","error","-f","f32le","-ar","\(rate)","-ac","2","-probesize","32","-analyzeduration","0","-i","pipe:0","-af","ebur128=metadata=1:peak=true,ametadata=print:file=-:direct=1","-f","null","-"]
        proc.standardInput=input; proc.standardOutput=output
        proc.standardError=FileHandle.nullDevice
        for fd in [input.fileHandleForWriting.fileDescriptor,output.fileHandleForReading.fileDescriptor] {
            guard fcntl(fd,F_SETFL,fcntl(fd,F_GETFL)|O_NONBLOCK)>=0 else {throw Failure("无法打开响度管道")}
        }
        try proc.run()
    }
    func stop(){
        try? input.fileHandleForWriting.close()
        if proc.isRunning { proc.terminate() }
        for _ in 0..<40 {if !proc.isRunning {return}; usleep(10000)}
        if proc.isRunning {kill(proc.processIdentifier,SIGKILL)}
    }
    func consume(_ pcm:Data) throws {
        guard proc.isRunning else {throw Failure("FFmpeg 已停止")}
        try writeAll(input.fileHandleForWriting.fileDescriptor,pcm,"响度计算中断")
        var buf=[UInt8](repeating:0,count:4096)
        while true {
            let len=Darwin.read(output.fileHandleForReading.fileDescriptor,&buf,4096)
            if len<=0 {break}
            pending.append(contentsOf:buf.prefix(len))
        }
        while let end=pending.firstIndex(of:10) {
            let line=String(decoding:pending[..<end],as:UTF8.self)
            pending.removeSubrange(...end)
            guard line.hasPrefix("lavfi.r128.") else {continue}
            let pair=line.dropFirst(11).split(separator:"=")
            guard pair.count==2,let x=Float(pair[1]) else {continue}
            fields[String(pair[0])]=x
            if pair[0]=="true_peak",let i=fields["I"],let s=fields["S"],let m=fields["M"],let l=fields["LRA"] {
                values=[i,s,m,l,max(values[4],db(x))]
                lastUpdate=clockNS()
            }
        }
        if clockNS()-lastUpdate>5_000_000_000 {throw Failure("未收到响度数据")}
    }
}
typealias Report=(String,Bool)->Void
final class Stream {
    let fd:Int32, path:String, current:()->Bool, report:Report
    init(_ fd:Int32,_ path:String,_ current:@escaping ()->Bool,_ report:@escaping Report){
        self.fd=fd; self.path=path; self.current=current; self.report=report
    }
    func send(rate:Double,ring:Ring,simulate:Bool=false) throws {
        let meter=try Loudness(rate:Int(rate))
        defer {meter.stop()}
        let spectrum=Spectrum(rate:rate)
        var deadline=clockNS(), lastAudio=deadline, prev=deadline, lastCheck=deadline
        var seq:UInt32=0, frames=0
        var command=[UInt8](repeating:0,count:256)
        let sine:[Float]=simulate ? (0..<1600).map{ Float(0.5*sin(2*Double.pi*Double($0/2)/48)) } : []
        while current() {
            let now=clockNS()
            if now-lastCheck>=150_000_000 {
                guard meter_present(fd,path) != 0 else {throw Failure("USB 已断开")}
                lastCheck=now
            }
            let count=Darwin.read(fd,&command,256)
            if count>0 && command.prefix(count).contains(82) {report("正在重置测量",false); return}
            if count<0 && errno != EAGAIN && errno != EINTR {throw Failure("USB 已断开")}
            if simulate {
                sine.withUnsafeBytes { ptr in
                    var list=AudioBufferList(mNumberBuffers:1,mBuffers:AudioBuffer(mNumberChannels:2,mDataByteSize:UInt32(ptr.count),mData:UnsafeMutableRawPointer(mutating:ptr.baseAddress)))
                    ring.consume(&list)
                }
            }
            let pcm=try ring.drain()
            if pcm.isEmpty {
                if now-lastAudio>4_000_000_000 {throw Failure("没有系统音频，请检查录音权限")}
                usleep(2500); continue
            }
            lastAudio=now
            try meter.consume(pcm)
            if let (l,r)=ring.snapshot() {
                var frame=packet(l,r,spectrum,seq)
                frame.removeLast(4)
                frame[4]=2; frame[5]=0xac; frame[6]=1
                for value in meter.values {frame.putFloat(value)}
                frame.put32(crc32(frame))
                try writeAll(fd,frame,"串口写入中断")
                seq &+= 1; frames+=1
                if seq==1 { prev=now; frames=0; report("正在发送 · \(Int(rate)) Hz",true) }
                if now-prev>=2_000_000_000 {
                    let fps=Double(frames)*1e9/Double(now-prev)
                    report(String(format:"发送中 · %.1f fps · %.1f kHz",fps,rate/1000),true)
                    frames=0; prev=now
                }
            }
            deadline+=16_666_667
            let done=clockNS()
            if deadline>done {Thread.sleep(forTimeInterval:Double(deadline-done)/1e9)}
            else if done-deadline>33_333_334 {deadline=done}
        }
    }
}
