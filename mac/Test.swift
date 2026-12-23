import Foundation
@main struct Test {
    static func main() {
        signal(SIGPIPE,SIG_IGN)
        let worker=Service(path:CommandLine.arguments[1],simulate:true){ status,_ in log(status) }
        worker.start()
        while let line=readLine(){
            if line=="quit" {break}
            if line=="sleep" {worker.change(sleep:true)}
            if line=="wake" {worker.change(sleep:false)}
            if line=="pause" {worker.change(pause:true)}
            if line=="resume" {worker.change(pause:false)}
        }
        worker.change(end:true)
        if worker.done.wait(timeout:.now()+2) != .success {exit(1)}
    }
}
