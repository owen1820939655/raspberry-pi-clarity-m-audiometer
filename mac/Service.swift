import Foundation

final class Service {
    let path:String, simulate:Bool, report:Report
    private var generation=0, paused=false, sleeping=false, ending=false
    private let lock=NSLock()
    let done=DispatchGroup()
    init(path:String,simulate:Bool=false,report:@escaping Report){
        self.path=path; self.simulate=simulate; self.report=report
    }
    func change(pause:Bool?=nil,sleep:Bool?=nil,end:Bool=false){
        lock.lock(); defer { lock.unlock() }
        if let pause {paused=pause}
        if let sleep {sleeping=sleep}
        if end {ending=true}
        generation &+= 1
    }
    func state()->(Int,Bool,Bool) {
        lock.lock(); defer {lock.unlock()}
        return (generation,paused || sleeping,ending)
    }
    func attempt(_ token:Int) throws {
        // Older Python senders may not have set TIOCEXCL. Do not mix their
        // packets with this stream or change their UART settings.
        if !simulate {
            let check=Process()
            check.executableURL=URL(fileURLWithPath:"/usr/sbin/lsof")
            check.arguments=["-nP","-t",path]
            check.standardOutput=FileHandle.nullDevice
            check.standardError=FileHandle.nullDevice
            try check.run()
            check.waitUntilExit()
            if check.terminationStatus==0 {throw Failure("串口占用 · 等待旧程序退出")}
            if state().0 != token {return}
        }
        let fd=meter_open(path,simulate ? 1:0)
        if fd<0 {
            switch errno {
            case EBUSY: throw Failure("串口占用 · 等待旧程序退出")
            case ENOENT,ENXIO: throw Failure("等待 USB")
            case EPERM,EACCES: throw Failure("串口访问被拒绝")
            default: throw Failure("无法打开串口 · \(errno)")
            }
        }
        defer {close(fd)}
        report("USB 已连接 · 正在启动音频",false)
        let activity=ProcessInfo.processInfo.beginActivity(options:[.userInitiatedAllowingIdleSystemSleep],reason:"Audiometer 60 fps")
        defer {ProcessInfo.processInfo.endActivity(activity)}
        let s=Stream(fd,path,{self.state().0==token},report)
        if simulate {try s.send(rate:48000,ring:Ring(),simulate:true)}
        else {try capture(s)}
    }
    func start(){
        done.enter()
        DispatchQueue.global(qos:.userInitiated).async {
            defer {self.done.leave()}
            var last=""
            while true {
                let (token,idle,stop)=self.state()
                if stop {break}
                var status="", ticks=10
                if idle {status="已暂停"}
                else if self.path.isEmpty {status="请先选择串口"}
                else if !FileManager.default.fileExists(atPath:self.path) {status="等待 USB"}
                else {
                    do {
                        try autoreleasepool { try self.attempt(token) }
                        last=""; continue
                    } catch {
                        status="\(error)"; ticks=20
                        if !status.contains("串口占用") {last=""}
                    }
                }
                if last != status {self.report(status,false);last=status}
                for _ in 0..<ticks {if self.state().0 != token {break}; usleep(50000)}
            }
        }
    }
}
