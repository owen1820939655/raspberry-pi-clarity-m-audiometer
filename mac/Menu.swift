import AppKit
import ServiceManagement
import CoreAudio

@main
final class MenuApp:NSObject,NSApplicationDelegate,NSMenuDelegate {
    static func main(){
        signal(SIGPIPE,SIG_IGN)
        let app=NSApplication.shared
        let delegate=MenuApp()
        app.setActivationPolicy(.accessory)
        app.delegate=delegate
        withExtendedLifetime(delegate){app.run()}
    }
    let bar=NSStatusBar.system.statusItem(withLength:NSStatusItem.variableLength)
    let menu=NSMenu()
    let login=SMAppService.mainApp
    var stateItem=NSMenuItem(),loginItem=NSMenuItem(),pauseItem=NSMenuItem()
    var paused=false,registrationError=false
    private let portKey = "SerialPort"
    private var selectedPort: String {
        let path = UserDefaults.standard.string(forKey: portKey) ?? ""
        return path.hasPrefix("/dev/cu.") && !path.dropFirst(5).contains("/") ? path : ""
    }
    private let ports = NSMenu()
    private func refreshPorts() {
        ports.removeAllItems()
        let devices = ((try? FileManager.default.contentsOfDirectory(atPath: "/dev")) ?? [])
            .filter { $0.hasPrefix("cu.usb") || $0.hasPrefix("cu.wch") || $0.hasPrefix("cu.SLAB") }
            .map { "/dev/" + $0 }.sorted()
        for path in devices {
            let item = NSMenuItem(title: path, action: #selector(selectPort(_:)), keyEquivalent: "")
            item.target = self
            item.representedObject = path
            item.state = path == selectedPort ? .on : .off
            ports.addItem(item)
        }
        if devices.isEmpty {
            ports.addItem(withTitle: "未找到 USB 串口", action: nil, keyEquivalent: "")
        }
    }
    @objc private func selectPort(_ item: NSMenuItem) {
        guard let path = item.representedObject as? String else { return }
        UserDefaults.standard.set(path, forKey: portKey)
        // Restart the menu extra so the previous worker releases its file descriptor first.
        if path != service.path {
            let alert = NSAlert()
            alert.messageText = "已保存串口，请退出并重新打开 Audiometer"
            alert.informativeText = path
            alert.addButton(withTitle: "退出")
            alert.addButton(withTitle: "稍后")
            if alert.runModal() == .alertFirstButtonReturn { quit() }
        }
    }
    lazy var service=Service(path: selectedPort) { [weak self] status,active in
        DispatchQueue.main.async {self?.display(status,active)}
    }
    func display(_ text:String,_ active:Bool){
        let label=paused ? "已暂停" : text
        stateItem.title=label
        bar.button?.toolTip="Audiometer · "+label
        let symbol=paused ? "pause.circle" : active ? "waveform" : "waveform.slash"
        bar.button?.image=NSImage(systemSymbolName:symbol,accessibilityDescription:"Audiometer · "+label)
        if bar.button?.image==nil { bar.button?.title="AM" }
    }
    @discardableResult func add(_ label:String,_ action:Selector?=nil)->NSMenuItem {
        let item=NSMenuItem(title:label,action:action,keyEquivalent:"")
        item.target=self
        menu.addItem(item)
        return item
    }
    func applicationDidFinishLaunching(_ note:Notification){
        bar.menu=menu; menu.delegate=self
        add("Audiometer")
        add("选择 USB 串口 / Serial port").submenu = ports
        stateItem=add("准备连接")
        menu.addItem(.separator())
        pauseItem=add("暂停发送",#selector(toggle))
        add("重新连接并重置测量",#selector(reconnect))
        menu.addItem(.separator())
        loginItem=add("登录时自动启动",#selector(toggleLogin))
        add("系统登录项设置…",#selector(settings))
        add("系统录音权限…",#selector(privacy))
        menu.addItem(.separator())
        add("退出 Audiometer",#selector(quit))
        display("准备连接",false)
        let center=NSWorkspace.shared.notificationCenter
        center.addObserver(self,selector:#selector(sleepNow),name:NSWorkspace.willSleepNotification,object:nil)
        center.addObserver(self,selector:#selector(wake),name:NSWorkspace.didWakeNotification,object:nil)
        if !UserDefaults.standard.bool(forKey:"configuredLogin") {
            if login.status == .notRegistered { register() }
            if login.status == .enabled || login.status == .requiresApproval {
                UserDefaults.standard.set(true,forKey:"configuredLogin")
            }
        }
        service.start()
        if registrationError || login.status == .requiresApproval || login.status == .notFound {
            let alert=NSAlert()
            alert.messageText="请确认 Audiometer 登录项"
            alert.informativeText="在“登录项与扩展”里允许 Audiometer 登录时打开。如果列表中没有它，请用加号添加此应用。"
            alert.addButton(withTitle:"打开登录项");alert.addButton(withTitle:"稍后")
            if alert.runModal() == .alertFirstButtonReturn {settings()}
        }
    }
    func menuWillOpen(_ menu:NSMenu){
        refreshPorts()
        loginItem.state=login.status == .enabled ? .on : .off
        loginItem.title=login.status == .requiresApproval ? "登录时自动启动（等待允许）" : "登录时自动启动"
    }
    func register(){
        do {try login.register(); registrationError=false}
        catch {registrationError=true}
    }
    @objc func toggleLogin(){
        switch login.status {
        case .enabled:
            do {try login.unregister(); UserDefaults.standard.set(true,forKey:"configuredLogin")}
            catch {settings()}
        case .notRegistered:
            register()
            if login.status != .enabled {settings()}
        default: settings()
        }
    }
    @objc func privacy(){NSWorkspace.shared.open(URL(string:"x-apple.systempreferences:com.apple.preference.security?Privacy_ScreenCapture")!)}
    @objc func settings(){SMAppService.openSystemSettingsLoginItems()}
    @objc func toggle(){
        paused.toggle()
        service.change(pause:paused)
        pauseItem.title=paused ? "恢复发送":"暂停发送"
        display("准备连接",false)
    }
    @objc func reconnect(){
        paused=false; pauseItem.title="暂停发送"
        service.change(pause:false)
        display("重新连接中",false)
    }
    @objc func sleepNow(){service.change(sleep:true)}
    @objc func wake(){service.change(sleep:false)}
    @objc func quit(){NSApp.terminate(nil)}
    func applicationWillTerminate(_ note:Notification){
        service.change(end:true)
        _=service.done.wait(timeout:.now()+1.2)
    }
}
