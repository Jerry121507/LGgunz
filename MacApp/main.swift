import AppKit
import WebKit
import SQLite3
import CryptoKit

let checkInstall = CommandLine.arguments.contains("--verify-install")
let checkLG = checkInstall && ProcessInfo.processInfo.environment["GUNZ_TEST_LG"] == "1"
func log(_ msg:String) {
    if checkInstall { FileHandle.standardError.write(Data((msg+"\n").utf8)) }
}
// Separate preferences for automated checks, never touch the player's settings in a test.
let preferences = checkInstall ? UserDefaults(suiteName:"local.jerry.gunz.check")! : UserDefaults.standard
let settingsKey = "offline.settings.v1"
let fullscreenKey = "offline.fullscreen"
let lobby = URL(string:"gunzlocal://town/Lobby.html")!
struct Catalog: Encodable {
    let weapons: WeaponCatalog
    let skins: [LocalSkin]
    let skinIndex: Int
    let maps: [LocalMap]
    let problems, overrides: [String]
    let selection: Int
    let useOverrides: Bool
    let message: String
}

@MainActor final class DataSource: NSObject, WKURLSchemeHandler {
    let dir = Bundle.main.resourceURL!
    var db:OpaquePointer?
    let library = Library()
    lazy var weapons = Weapons(library.root)
    var skinData: Data?
    var practiceSkin: Data?
    var rateAvailable = true
    var onFailure: ((String)->Void)?
    var assets: [String:Int] = [:]
    let types = ["bin":"application/octet-stream","js":"text/javascript","css":"text/css","html":"text/html; charset=utf-8","wasm":"application/wasm","ogg":"audio/ogg","mrs":"application/octet-stream","png":"image/png","jpg":"image/jpeg","jpeg":"image/jpeg"]
    func openDatabase() throws {
        if db != nil {return}
        guard sqlite3_open_v2(dir.appendingPathComponent("Town.data").path,&db,SQLITE_OPEN_READONLY,nil)==SQLITE_OK else { throw URLError(.cannotOpenFile) }
        var stmt:OpaquePointer?
        guard sqlite3_prepare_v2(db,"SELECT path,length(content) FROM files",-1,&stmt,nil)==SQLITE_OK else {throw URLError(.cannotOpenFile)}
        defer {sqlite3_finalize(stmt)}
        while sqlite3_step(stmt)==SQLITE_ROW {
            assets[String(cString:sqlite3_column_text(stmt,0))] = Int(sqlite3_column_int(stmt,1))
        }
    }
    // A data-only mask, never code. Keep optional artwork outside the settings store.
    func mistMask() -> String? {
        let file=library.root.appendingPathComponent("Effects/BloodMist/mist.png")
        guard file.resolvingSymlinksInPath().path == file.path,
              let info=try? file.resourceValues(forKeys:[.fileSizeKey,.isRegularFileKey]),
              info.isRegularFile==true,let size=info.fileSize, (33...2097152).contains(size),
              let data=try? Data(contentsOf:file), data.count==size,
              data.starts(with:[137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82]) else {return nil}
        for offset in [16,20] {
            let n=data[offset..<(offset+4)].reduce(0){$0*256+Int($1)}
            guard (1...2048).contains(n) else {return nil}
        }
        return data.base64EncodedString()
    }
    func read(_ path:String) throws -> Data {
        guard path.hasPrefix("/game-data/") else {
            let file = dir.appendingPathComponent("Site").appendingPathComponent(String(path.dropFirst()))
            if path == "/weapon-base.mrs" {
                guard let data=try library.weaponBase() else {throw SkinError()}
                return data
            }
            if path.hasPrefix("/weapon-file/"),let i=Int(file.deletingPathExtension().lastPathComponent) {
                return try weapons.read(i)
            }
            if path == "/wallpaper.jpg" {return try Data(contentsOf:Wallpaper.file)}
            if path == "/settings.js" {

                var initial = preferences.dictionary(forKey:settingsKey) ?? [:]
                if !rateAvailable {initial["frameRate"] = 60}
                initial["rateAvailable"] = rateAvailable
                initial["wallpaper"] = Wallpaper.installed
                var data = Data("window.localSettings=".utf8)
                data.append(try JSONSerialization.data(withJSONObject:initial))
                data.append(Data(";window.localFullScreen=\(NSApp.windows.contains(where: {$0.styleMask.contains(.fullScreen)}));\n".utf8))
                if let mask=mistMask(){data.append(Data("window.localMistMask='\(mask)';\n".utf8))}
                data.append(Data("window.localWeapons=".utf8))
                data.append(try JSONEncoder().encode(weapons.catalog))
                data.append(Data(";\n".utf8))
                data.append(try Data(contentsOf:file))
                return data
            }
            return try Data(contentsOf:file)
        }
        let key = String(path.dropFirst(11))
        if key == Weapons.model && weapons.choice.id != "auto" {
            if weapons.choice.id == "stock" {return try original(key)}
            if let data=try library.weaponBase() {return data}
        }
        if key == Skins.key, let skinData = practiceSkin ?? skinData {log("SKIN " + key); return skinData}
        if let data = try library.external(key) {log("EXTERNAL \(key)");return data}
        return try original(key)
    }
    func original(_ key: String) throws -> Data {
        try openDatabase()
        var stmt:OpaquePointer?
        guard sqlite3_prepare_v2(db,"SELECT content,sha256 FROM files WHERE path=?",-1,&stmt,nil)==SQLITE_OK else { throw URLError(.cannotOpenFile) }
        defer {sqlite3_finalize(stmt)}
        sqlite3_bind_text(stmt,1,key,-1,unsafeBitCast(-1,to:sqlite3_destructor_type.self))
        guard sqlite3_step(stmt)==SQLITE_ROW,let body=sqlite3_column_blob(stmt,0),let checksum=sqlite3_column_text(stmt,1) else { throw URLError(.fileDoesNotExist) }
        let data=Data(bytes:body,count:Int(sqlite3_column_bytes(stmt,0)))
        guard SHA256.hash(data:data).map({String(format:"%02x",$0)}).joined()==String(cString:checksum) else { throw URLError(.cannotDecodeContentData) }
        return data
    }
    func webView(_ webView:WKWebView, start task:WKURLSchemeTask) {
        do {
            guard let url=task.request.url, url.host=="town",
                  !url.path.contains(".."), !url.path.contains("\\") else { throw URLError(.badURL) }
            let bytes:Data, type:String
            if url.path.hasPrefix("/preview/"),let index = Int(url.lastPathComponent),
               let file = library.preview(index),let mime = types[file.pathExtension.lowercased()] {
                type = mime
                bytes = try Data(contentsOf:file)
            } else {
                guard let mime=types[url.pathExtension] else {throw URLError(.badURL)}
                type=mime
                bytes=try read(url.path)
            }
            log("LOAD \(url.path) \(bytes.count)")
            task.didReceive(HTTPURLResponse(url:url,statusCode:200,httpVersion:"HTTP/1.1",headerFields:["Content-Type":type,"Content-Length":String(bytes.count),"Cache-Control":"no-store"])!)
            task.didReceive(bytes)
            task.didFinish()
        } catch { log("Load failed \(task.request.url?.absoluteString ?? "") \(error)"); task.didFailWithError(error)
            if let url=task.request.url, url.path.hasPrefix("/game-data/"), url.pathExtension=="mrs" {onFailure?(url.lastPathComponent)}
        }
    }
    func webView(_ webView:WKWebView, stop task:WKURLSchemeTask) {}
}
@MainActor final class PlayWindow: NSWindow {
    weak var gameView:WKWebView?
    private(set) var captured = false
    private var lastPoint:NSPoint?
    private var horizontal:Double = 0
    private var vertical:Double = 0
    private var sending = false
    private var hideCursor = false
    private var swallowEscape = false
    var playing = false
    func toggleConsole() {
        let resume = captured
        releaseMouse()
        gameView?.evaluateJavaScript("window.togglePractice?.(\(resume))")
    }
    func toggleOptions() {
        let resume = captured
        releaseMouse()
        gameView?.evaluateJavaScript("window.toggleOptions?.(\(resume))")
    }

    func capture() {
        guard !captured, isKeyWindow, NSApp.isActive else {
            return
        }
        guard CGAssociateMouseAndMouseCursorPosition(0) == .success else { log("capture unavailable");return }
        NSCursor.hide()
        hideCursor = true
        captured=true
        lastPoint=nil
        horizontal=0; vertical=0
        gameView?.evaluateJavaScript("window.setGameCapture(true)")
        log("capture on")
    }
    func releaseMouse() {
        guard captured else{return}
        captured=false
        CGAssociateMouseAndMouseCursorPosition(1)
        if hideCursor {NSCursor.unhide();hideCursor=false}
        horizontal=0;vertical=0
        gameView?.evaluateJavaScript("window.setGameCapture(false)")
        log("capture off")
    }
    private func sendDelta() {
        guard captured, !sending else {return}
        let x=Int(horizontal), y=Int(vertical)
        guard x != 0 || y != 0 else {return}
        horizontal-=Double(x); vertical-=Double(y)
        sending=true
        gameView?.evaluateJavaScript("window.gameMotion(\(x),\(y))"){ [weak self] _,err in
            if let error=err {log("Motion error \(error)")}
            self?.sending=false
            self?.sendDelta()
        }
    }
    override func resignKey() {
        swallowEscape=false
        releaseMouse()
        super.resignKey()
    }
    override func sendEvent(_ event:NSEvent) {
        if playing && (event.type == .keyDown || event.type == .keyUp) &&
           event.keyCode==120 &&
           event.modifierFlags.intersection([.command,.control,.option]).isEmpty {
            if event.type == .keyDown && !event.isARepeat {
                toggleConsole()
            }
            return
        }
        if event.type == .keyDown && event.keyCode==53 && (playing || swallowEscape) {
            if !swallowEscape && !event.isARepeat {toggleOptions()}
            swallowEscape=true
            return
        }
        if event.type == .keyUp && event.keyCode==53 && swallowEscape {
            swallowEscape=false;return
        }
        if captured {
            switch event.type {
            case .mouseMoved,.leftMouseDragged,.rightMouseDragged,.otherMouseDragged:
                var dx=event.deltaX, dy=event.deltaY
                if dx == 0 && dy == 0, let previous=lastPoint {
                    dx=event.locationInWindow.x-previous.x
                    dy=previous.y-event.locationInWindow.y
                }
                lastPoint=event.locationInWindow
                horizontal+=dx;vertical+=dy
                sendDelta()
                return
            case .leftMouseDown,.rightMouseDown,.otherMouseDown:
                lastPoint=event.locationInWindow
            default: break
            }
        }
        super.sendEvent(event)
    }
}

@MainActor final class Game: NSObject, NSApplicationDelegate, WKNavigationDelegate, WKScriptMessageHandler, NSWindowDelegate {
    var window:PlayWindow!
    var view:WKWebView!
    let source=DataSource()
    var currentURL = lobby
    var selected: LocalMap?
    var useOverrides = true
    lazy var wardrobe = Skins(root:source.library.root)
    var skins = [LocalSkin.original]
    var skinIndex = 0
    var skinID = preferences.string(forKey:"offline.skin") ?? ""
    func selectSkin(_ index:Int) throws {
        guard skins.indices.contains(index) else { throw SkinError("请刷新人物列表") }
        let skin = skins[index]
        let bytes = try wardrobe.load(skin,original:source.original)
        source.skinData = bytes
        skinIndex = index
        skinID = skin.id
        preferences.set(skinID, forKey:"offline.skin")
        log("SELECTED " + skin.name)
    }
    func scanSkins() {
        do {skins = try wardrobe.list()}
        catch {skins = [.original]; notice = "无法读取 Skins 文件夹"}
        if let index = skins.firstIndex(where:{$0.id == skinID}) {
            skinIndex = index
        } else {
            if !skinID.isEmpty { notice = "找不到上次选择的皮肤，已切回原版。"}
            try? selectSkin(0)
        }
        source.skinData = nil
    }
    func chooseSkin(_ index:Int) {
        do {
            try selectSkin(index)
            view.evaluateJavaScript("window.skinSelected(\(index))") { _,error in
                guard checkInstall else {return}
                if error != nil || ProcessInfo.processInfo.environment["GUNZ_TEST_REJECT"] != nil {exit(4)}
                self.view.evaluateJavaScript("!document.getElementById('dialog').open && document.getElementById('skinName').textContent === catalog.skins[\(index)].name") { ok,_ in
                    guard ok as? Bool == true else {exit(4)}
                    self.view.evaluateJavaScript("document.getElementById('play').click()")
                }
            }
        } catch {
            let text = (error as? SkinError)?.message ?? "文件读取失败，请刷新后重试"
            view.callAsyncJavaScript("window.skinRejected(message)",arguments:["message":text],in:nil,in:.page) { _ in
                guard checkInstall else {return}
                log("REJECTED " + text)
                self.view.evaluateJavaScript("document.getElementById('dialog').open && !document.getElementById('skinStatus').hidden") { ok,_ in
                    exit(ok as? Bool == true && ProcessInfo.processInfo.environment["GUNZ_TEST_REJECT"] != nil ? 0 : 4)
                }
            }
        }
    }
    func applicationDidBecomeActive(_ notification:Notification) {
        if currentURL == lobby, view?.url == lobby, !view.isLoading {
            view.evaluateJavaScript("window.refreshWardrobe?.()")
        }
    }
    var notice = ""
    var watchdog: DispatchWorkItem?
    var tested = false
    var ready = false
    func applicationDidFinishLaunching(_ notification:Notification) {
        let bar=NSMenu()
        let main=NSMenu()
        let item=NSMenuItem(); bar.addItem(item); item.submenu=main
        main.addItem(withTitle:"游戏设置…",action:#selector(options),keyEquivalent:",").target=self
        main.addItem(withTitle:"练习控制台",action:#selector(console),keyEquivalent:"k").target=self
        main.addItem(withTitle:"返回大厅", action:#selector(showLobby), keyEquivalent:"l").target=self
        main.addItem(withTitle:"打开地图文件夹", action:#selector(openMaps), keyEquivalent:"o").target=self
        main.addItem(withTitle:"刷新大厅或重新进入地图", action:#selector(reloadGame), keyEquivalent:"r").target=self
        main.addItem(withTitle:"切换全屏", action:#selector(NSWindow.toggleFullScreen(_:)), keyEquivalent:"f").keyEquivalentModifierMask=[.control,.command]
        main.addItem(.separator())
        main.addItem(withTitle:"关闭窗口", action:#selector(NSWindow.performClose(_:)), keyEquivalent:"w")
        main.addItem(withTitle:"隐藏 GunZ", action:#selector(NSApplication.hide(_:)), keyEquivalent:"h")
        main.addItem(withTitle:"退出 GunZ", action:#selector(NSApplication.terminate(_:)), keyEquivalent:"q")
        let editItem=NSMenuItem()
        let edit=NSMenu(title:"编辑")
        bar.addItem(editItem)
        editItem.submenu=edit
        for (title,action,key) in [("剪切","cut:","x"),("复制","copy:","c"),("粘贴","paste:","v"),("全选","selectAll:","a")] {
            edit.addItem(withTitle:title,action:Selector(action),keyEquivalent:key)
        }
        NSApp.mainMenu=bar
        let config=WKWebViewConfiguration()
        if checkInstall, #available(macOS 14.0,*) { config.preferences.inactiveSchedulingPolicy = .none }
        // WebKit decides the animation cadence when creating the view. Keep it
        // unlocked here so the offline game can switch rates without a reload.
        source.rateAvailable = SetHighRefresh(config.preferences, true)
        config.setURLSchemeHandler(source, forURLScheme:"gunzlocal")
        config.mediaTypesRequiringUserActionForPlayback=[]
        let controller=config.userContentController
        controller.add(self,name:"gameHost")
        let script=(try! String(contentsOf:Bundle.main.url(forResource:"host",withExtension:"js")!,encoding:.utf8))
        controller.addUserScript(WKUserScript(source:script,injectionTime:.atDocumentStart,forMainFrameOnly:true))
        view=WKWebView(frame:.zero,configuration:config)
        view.navigationDelegate=self
        view.allowsBackForwardNavigationGestures=false
        view.underPageBackgroundColor = .black
        let area=NSScreen.main?.visibleFrame.size ?? NSSize(width:1300,height:860)
        let width=min(1152,area.width*0.88,(area.height-70)*1.6)
        window=PlayWindow(contentRect:NSRect(x:0,y:0,width:width,height:width/1.6),styleMask:[.titled,.closable,.miniaturizable,.resizable],backing:.buffered,defer:false)
        window.isReleasedWhenClosed=false
        window.delegate=self
        window.title="GunZ"
        window.backgroundColor = .black
        window.contentView=view
        window.gameView=view
        window.contentMinSize=NSSize(width:640,height:480)
        window.collectionBehavior = [.fullScreenPrimary]
        window.center()
        window.acceptsMouseMovedEvents=true
        if checkInstall {
            window.ignoresMouseEvents = true
            window.setContentSize(NSSize(width:640,height:480))
            if let screen=NSScreen.main { window.setFrameOrigin(screen.visibleFrame.origin) }
            window.orderFront(nil)
            DispatchQueue.main.asyncAfter(deadline:.now()+20){ exit(2) }
        } else {
            NSApp.activate(ignoringOtherApps:true)
            window.makeKeyAndOrderFront(nil)
            window.makeFirstResponder(view)
        }
        source.onFailure = { [weak self] key in self?.fail("无法读取 " + key) }
        showLobby()
        if !checkInstall && preferences.bool(forKey:fullscreenKey) && !window.styleMask.contains(.fullScreen) {
            window.toggleFullScreen(nil)
        }
    }
    @objc func console() { window.toggleConsole() }
    @objc func options() { window.toggleOptions() }
    func syncFullscreen() {
        let enabled = window.styleMask.contains(.fullScreen)
        preferences.set(enabled,forKey:fullscreenKey)
        view.evaluateJavaScript("window.setWindowMode?.(\(enabled))")
    }
    func windowDidEnterFullScreen(_ notification:Notification) {syncFullscreen()}
    func windowDidExitFullScreen(_ notification:Notification) {syncFullscreen()}
    func windowDidFailToEnterFullScreen(_ window:NSWindow) {syncFullscreen()}
    func windowDidFailToExitFullScreen(_ window:NSWindow) {syncFullscreen()}
    func windowDidResignKey(_ notification:Notification) { releaseInputs() }
    func applicationWillResignActive(_ notification:Notification) { releaseInputs() }
    func windowWillClose(_ notification:Notification) {window.releaseMouse()}
    func applicationWillTerminate(_ notification:Notification) {window?.releaseMouse()}
    func releaseInputs() {
        window?.releaseMouse()
        view?.evaluateJavaScript("window.clearGameInputs?.()")
    }
    @objc func openMaps() {
        let folder=source.library.root.appendingPathComponent("Maps")
        try? FileManager.default.createDirectory(at:folder,withIntermediateDirectories:true)
        NSWorkspace.shared.open(folder)
    }
    func navigate(_ url:URL) {
        watchdog?.cancel()
        releaseInputs()
        window.playing = url != lobby
        window.titleVisibility = window.playing ? .visible : .hidden
        currentURL = url
        window.makeFirstResponder(view)
        view.load(URLRequest(url:url,cachePolicy:.reloadIgnoringLocalCacheData))
    }
    @objc func showLobby() {
        window.title="GunZ · 离线大厅"
        navigate(lobby)
    }
    func refresh() {
        let library = source.library
        do {
            try source.openDatabase()
            library.scan(source.assets)
            scanSkins()
            source.weapons.scan()
            let index = library.maps.firstIndex(where:{$0.file == selected?.file}) ?? 0
            let catalog = Catalog(weapons:source.weapons.catalog,skins:skins,skinIndex:skinIndex,maps:library.maps, problems:library.problems,
                overrides:library.overrides.keys.sorted(), selection:index, useOverrides:useOverrides, message:notice)
            let json = String(decoding:try JSONEncoder().encode(catalog),as:UTF8.self)
            notice = ""
            view.evaluateJavaScript("window.populate(\(json))") { [weak self] _,err in
                guard let self,checkInstall else {return}
                log("LOBBY " + json)
                if let err {log(err.localizedDescription);exit(3)}
                if self.tested {log("Standalone runtime ready. Lobby restored.");exit(0)}
                if let expected=ProcessInfo.processInfo.environment["GUNZ_TEST_WEAPON"],
                   self.source.weapons.choice.id != expected {
                    guard self.source.weapons.catalog.files.contains(expected) else {exit(4)}
                    self.view.callAsyncJavaScript("""
                        document.getElementById('weapon').click();
                        Array.from(document.querySelectorAll('#weaponList button')).find(b=>b.title===expected).click();
                        const apply=document.getElementById('weaponApply');
                        for(let i=0;i<100 && apply.disabled;i++)await new Promise(r=>setTimeout(r,50));
                        if(apply.disabled)throw Error(document.getElementById('weaponStatus').textContent);
                        apply.click();
                        """,arguments:["expected":expected],in:nil,in:.page) { result in
                            if case .failure(let error)=result {log(error.localizedDescription);exit(4)}
                    }
                    return
                }
                if checkLG {
                    guard let row = self.source.library.maps.firstIndex(where:{$0.name.lowercased()=="thunderstruck"}) else {exit(4)}
                    self.view.evaluateJavaScript("document.querySelectorAll('#maps button')[\(row)].click();document.getElementById('lg-mode').click()")
                    return
                }
                let row = Int(ProcessInfo.processInfo.environment["GUNZ_TEST_ROW"] ?? "0") ?? 0
                if let test = ProcessInfo.processInfo.environment["GUNZ_TEST_SKIN"], let id=Int(test) {
                    self.view.evaluateJavaScript("document.getElementById('skin').click(); document.querySelectorAll('#skinList button')[\(id)].click()") { _,error in
                        if let error { log(error.localizedDescription);exit(4) }
                    }
                    return
                }
                self.view.evaluateJavaScript("document.querySelectorAll('#maps button')[\(row)].click();document.getElementById('play').click()")
            }
        } catch {window.title="GunZ · 无法读取内置 Town.data"}
    }
    func play(_ map:LocalMap, openConsole:Bool = false, challenge:Bool = false) {
        do {
            if skinIndex != 0 && source.skinData == nil { try selectSkin(skinIndex) }
        } catch {
            notice = "无法加载「" + skins[skinIndex].name + "」：" + error.localizedDescription + "。已切回原版。"
            try? selectSkin(0)
            if checkInstall {log(notice);exit(3)}
            if currentURL == lobby {refresh()} else {showLobby()}
            return
        }
        source.practiceSkin = nil
        if map.name.lowercased()=="thunderstruck",
           let outfit=skins.first(where:{$0.id.lowercased()=="sasuke_drancer.zip"}) {
            do {
                source.practiceSkin=try wardrobe.withTarget(outfit,player:source.skinData,original:source.original)
                log("TARGET " + outfit.name)
            } catch { log("TARGET fallback " + error.localizedDescription) }
        }
        selected = map
        source.library.select(map,useOverrides:useOverrides)
        ready = false
        var url=URLComponents(string:"gunzlocal://town/GunzWasm.html?server_mode=local")!
        url.queryItems!.append(URLQueryItem(name:"map",value:map.name))
        if challenge && map.name.lowercased()=="thunderstruck" {url.queryItems!.append(URLQueryItem(name:"lg",value:"1"))}
        if openConsole {url.queryItems!.append(URLQueryItem(name:"console",value:"1"))}
        window.title="GunZ · " + map.name + "     Esc 设置与控制台   ·   ⌘L 返回大厅"
        navigate(url.url!)
        let timeout = DispatchWorkItem { [weak self] in
            if self?.ready == false { self?.fail("地图加载超时") }
        }
        watchdog = timeout
        DispatchQueue.main.asyncAfter(deadline:.now()+45,execute:timeout)
    }
    func fail(_ reason:String) {
        guard currentURL != lobby else {return}
        if checkInstall {log("FAILED " + reason);exit(3)}
        if skinIndex != 0 {
            try? selectSkin(0)
            notice = reason + "。已切回原版，请检查皮肤和地图包。"
        } else {notice = reason + "。请检查地图包，或关闭资源替换后选择内置 Town。"}
        showLobby()
    }
    @objc func reloadGame() {
        if currentURL == lobby {refresh()}
        else if let map=selected {play(map,challenge:currentURL.query?.contains("lg=1")==true)}
    }
    func webView(_ webView:WKWebView, didFinish navigation:WKNavigation!) {
        if currentURL == lobby && webView.url == lobby {refresh()}
    }
    func webView(_ webView:WKWebView,decidePolicyFor action:WKNavigationAction,decisionHandler:@escaping(WKNavigationActionPolicy)->Void) {
        decisionHandler(action.request.url==currentURL && action.targetFrame?.isMainFrame==true ? .allow:.cancel)
    }
    func userContentController(_ controller:WKUserContentController,didReceive message:WKScriptMessage) {
        guard message.frameInfo.isMainFrame, message.frameInfo.request.url?.path == currentURL.path,
              let value=message.body as? String else{return}
        if value == "wallpaper:pick" {chooseWallpaper(); return}
        if value == "wallpaper:reset" {
            do {try Wallpaper.reset(); wallpaperChanged("ok")}
            catch {wallpaperChanged("error")}
            return
        }
        if value.hasPrefix("settings:") {
            let json = Data(value.dropFirst(9).utf8)
            guard json.count < 16384, var object = try? JSONSerialization.jsonObject(with:json) as? [String:Any],
                  PropertyListSerialization.propertyList(object,isValidFor:.binary) else {return}
            if !source.rateAvailable || (object["frameRate"] as? Int) == 60 {
                object["frameRate"] = 60
            } else {
                object["frameRate"] = 120
            }
            preferences.set(object,forKey:settingsKey)
            view.evaluateJavaScript("window.settingsSaved?.()")
            return
        }
        if value == "fullscreen:on" || value == "fullscreen:off" {
            if (value == "fullscreen:on") != window.styleMask.contains(.fullScreen) {
                window.toggleFullScreen(nil)
            } else {syncFullscreen()}
            return
        }
        if currentURL == lobby {
            switch value {
            case "refresh": refresh()
            case "maps": openMaps()
            case "weapon-import": importWeapon()
            case "weapons":
                if let folder=try? source.weapons.folder() {NSWorkspace.shared.open(folder)}
            case "skins":
                try? FileManager.default.createDirectory(at:wardrobe.folder,withIntermediateDirectories:true)
                NSWorkspace.shared.open(wardrobe.folder)
            case "root": NSWorkspace.shared.open(source.library.root)
            case "overrides:on": useOverrides=true
            case "overrides:off": useOverrides=false
            default:
                if value.hasPrefix("weapon:") {
                    do {
                        try source.weapons.select(String(value.dropFirst(7)))
                        weaponReply("selected")
                        if checkInstall {refresh()}
                    }
                    catch {weaponReply(error:"皮肤已移走，请刷新后重试。")}
                    return
                }
                if value.hasPrefix("skin:"), let i=Int(value.dropFirst(5)) { chooseSkin(i); return }
                if value.hasPrefix("console:"), let i=Int(value.dropFirst(8)), source.library.maps.indices.contains(i) {
                    play(source.library.maps[i],openConsole:true)
                    return
                }
                if value.hasPrefix("challenge:"), let i=Int(value.dropFirst(10)), source.library.maps.indices.contains(i) {
                    play(source.library.maps[i],challenge:true)
                }
                if value.hasPrefix("play:"), let i=Int(value.dropFirst(5)), source.library.maps.indices.contains(i) {
                    play(source.library.maps[i])
                }
            }
            return
        }
        switch value {
        case "capture": if !checkInstall {window.capture()}
        case "release": window.releaseMouse()
        case "lobby": showLobby()
        case "failed": fail("地图或游戏资源不兼容")
        case "ready":
            watchdog?.cancel()
            ready = true
            if checkInstall {
                DispatchQueue.main.asyncAfter(deadline:.now()+1.0) {
                    let verifyWeapon=ProcessInfo.processInfo.environment["GUNZ_TEST_WEAPON"] != nil
                    let weaponCheck=verifyWeapon ? "window.weaponLoaded===window.localWeapons.choice.id && " : ""
                    self.view.evaluateJavaScript(weaponCheck+"typeof Module._WasmLocalMachineGun === 'undefined' && !document.querySelector('#gz-open-armory') && document.getElementById('canvas').width > 0 && !document.getElementById('launch-overlay') && !!Module.HEAPU8 && !document.getElementById('status').textContent.includes('Exception')") { ok,error in
                        guard ok as? Bool == true else {exit(3)}
                        if verifyWeapon {log("WEAPON " + self.source.weapons.choice.id)}
                        if checkLG {
                            self.view.evaluateJavaScript("document.querySelector('#lg-panel').open && Module._PracticeGet(30)===1 && (document.querySelector('#lg-go').click(), Module._PracticeGet(30)===2)") { started,_ in
                                guard started as? Bool == true else {log("LG start failed");exit(4)}
                                DispatchQueue.main.asyncAfter(deadline:.now()+4) {
                                    self.view.evaluateJavaScript("Module._PracticeGet(30)===3 && Module._PracticeGet(31)<60000 && !document.querySelector('#lg-hud').hidden") { live,_ in
                                        guard live as? Bool == true else {log("LG timer failed");exit(4)}
                                        log("LG Ready -> Countdown -> Live OK")
                                        self.tested = true
                                        self.showLobby()
                                    }
                                }
                            }
                            return
                        }
                        self.tested = true
                        self.showLobby()
                    }
                }
            }
        default: break
        }
    }
    func webViewWebContentProcessDidTerminate(_ webView:WKWebView) {
        window.releaseMouse()
        if currentURL == lobby {showLobby()} else {fail("游戏进程已退出")}
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ sender:NSApplication)->Bool {true}
}
MainActor.assumeIsolated {
let app=NSApplication.shared
let game=Game()
app.setActivationPolicy(checkInstall ? .accessory : .regular)
app.delegate=game
app.run()
}
