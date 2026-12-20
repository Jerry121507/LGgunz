import Foundation
import WebKit

/// The only origin used by the app. Each request resolves to a file in the bundle.
@MainActor final class OfflineGame: NSObject, WKURLSchemeHandler, WKScriptMessageHandler, WKNavigationDelegate {
    private let root: URL
    private let prefs: UserDefaults
    private let maps: [String]
    private let skinCount: Int
    private var catalog: [String:Any]
    private var current = URL(string:"gunzlocal://town/Lobby.html")!
    private var watchdog: DispatchWorkItem?
    private var ready = false
    private var skin: Int
    private var selection: Int
    private var overrides: Bool
    var captured: ((Bool)->Void)?
    var onReady: (() -> Void)?
    var onError: ((String)->Void)?
    var pickPhoto: (() -> Void)?
    var photoURL: URL { FileManager.default.urls(for:.applicationSupportDirectory,in:.userDomainMask)[0].appendingPathComponent("wallpaper.jpg") }
    private var photoExists: Bool { FileManager.default.fileExists(atPath:photoURL.path) }
    private(set) var view: WKWebView!
    private let types = ["js":"text/javascript","css":"text/css","html":"text/html; charset=utf-8",
                         "wasm":"application/wasm","ogg":"audio/ogg","mrs":"application/octet-stream",
                         "png":"image/png","jpg":"image/jpeg","jpeg":"image/jpeg"]

    init(root:URL, prefs:UserDefaults = .standard, highRate:Bool = false) throws {
        self.root = root
        self.prefs = prefs
        let data = try Data(contentsOf:root.appendingPathComponent("catalog.json"))
        guard let dict = try JSONSerialization.jsonObject(with:data) as? [String:Any],
              let list = dict["maps"] as? [[String:Any]], let skins = dict["skins"] as? [[String:Any]],
              !list.isEmpty, !skins.isEmpty else { throw URLError(.cannotDecodeContentData) }
        catalog = dict
        maps = list.compactMap{$0["name"] as? String}
        guard maps.count == list.count else { throw URLError(.cannotDecodeContentData) }
        skinCount = skins.count
        skin = skins.indices.contains(prefs.integer(forKey:"skin")) ? prefs.integer(forKey:"skin") : 0
        selection = list.indices.contains(prefs.integer(forKey:"map")) ? prefs.integer(forKey:"map") : 0
        overrides = prefs.object(forKey:"overrides") as? Bool ?? true
        super.init()
        let config = WKWebViewConfiguration()
        config.websiteDataStore = .nonPersistent()
        config.setURLSchemeHandler(self,forURLScheme:"gunzlocal")
        config.mediaTypesRequiringUserActionForPlayback = []
        #if os(iOS)
        config.allowsInlineMediaPlayback = true
        #else
        config.preferences.inactiveSchedulingPolicy = .none
        #endif
        let controller = config.userContentController
        controller.add(self,name:"gameHost")
        let host = try String(contentsOf:root.appendingPathComponent("host.js"),encoding:.utf8)
        controller.addUserScript(WKUserScript(source:host,injectionTime:.atDocumentStart,forMainFrameOnly:true))
        let mask = try String(contentsOf:root.appendingPathComponent("mist.txt"),encoding:.utf8)
        bootstrap = "window.localFullScreen=true;window.localMistMask='" + mask + "';"
        self.highRate = highRate
        view = WKWebView(frame:.zero,configuration:config)
        view.navigationDelegate = self
        view.allowsBackForwardNavigationGestures = false
        view.underPageBackgroundColor = .black
    }
    private var bootstrap = ""
    private var highRate = false
    func js(_ source:String) { view.evaluateJavaScript(source,completionHandler:nil) }
    func start(_ message:String = "") {
        catalog["message"] = message
        navigate(URL(string:"gunzlocal://town/Lobby.html")!)
    }
    private func navigate(_ url:URL) {
        watchdog?.cancel()
        ready = false
        captured?(false)
        current = url
        view.load(URLRequest(url:url,cachePolicy:.reloadIgnoringLocalCacheData))
        if url.path == "/GunzWasm.html" {
            let item = DispatchWorkItem { [weak self] in
                guard let self, !self.ready, self.current == url else {return}
                self.fail("地图加载超时，请重试。")
            }
            watchdog = item
            DispatchQueue.main.asyncAfter(deadline:.now()+70,execute:item)
        }
    }
    private func fail(_ message:String) {
        onError?(message)
        if current.path != "/Lobby.html" {start(message)}
    }
    private func read(_ path:String) throws -> (Data,String) {
        guard path.hasPrefix("/"), !path.contains(".."), !path.contains("\\") else {throw URLError(.badURL)}
        var key = String(path.dropFirst())
        if path.hasPrefix("/preview/") {
            guard let ext = ["jpg","jpeg","png"].first(where:{FileManager.default.fileExists(atPath:root.appendingPathComponent(key+"."+$0).path)}) else {throw URLError(.fileDoesNotExist)}
            key += "." + ext
        }
        if path == "/game-data/Model/woman-base.mrs" {
            let variant = maps[selection].lowercased() == "thunderstruck" ? "practice" : "solo"
            let outfit = "outfits/\(variant)-\(skin).mrs"
            if FileManager.default.fileExists(atPath:root.appendingPathComponent(outfit).path) {key = outfit}
        } else if path.hasPrefix("/game-data/"), overrides {
            let custom = "overrides/" + path.dropFirst(11)
            if FileManager.default.fileExists(atPath:root.appendingPathComponent(String(custom)).path) {key = String(custom)}
        }
        let file = path == "/wallpaper.jpg" ? photoURL : root.appendingPathComponent(key)
        guard let mime = types[file.pathExtension] else {throw URLError(.badURL)}
        var data = try Data(contentsOf:file,options:.mappedIfSafe)
        if path == "/settings.js" {
            var settings = prefs.dictionary(forKey:"game") ?? [:]
            settings["rateAvailable"] = highRate
            settings["wallpaper"] = photoExists
            var head = Data((bootstrap+"window.localSettings=").utf8)
            head.append(try JSONSerialization.data(withJSONObject:settings))
            head.append(Data(";window.padPrefs=".utf8))
            head.append(try JSONSerialization.data(withJSONObject:prefs.dictionary(forKey:"pad") ?? [:]))
            head.append(Data(";\n".utf8))
            head.append(data)
            data = head
        }
        return (data,mime)
    }
    func webView(_ webView:WKWebView,start task:WKURLSchemeTask) {
        do {
            guard let url = task.request.url, url.host == "town", url.scheme == "gunzlocal" else {throw URLError(.badURL)}
            let (bytes,mime) = try read(url.path)
            guard let response = HTTPURLResponse(url:url,statusCode:200,httpVersion:"HTTP/1.1",
                headerFields:["Content-Type":mime,"Content-Length":String(bytes.count),"Cache-Control":"no-store"]) else {throw URLError(.badServerResponse)}
            task.didReceive(response)
            task.didReceive(bytes)
            task.didFinish()
        } catch { task.didFailWithError(error) }
    }
    func webView(_ webView:WKWebView,stop task:WKURLSchemeTask) {}
    func webView(_ webView:WKWebView,decidePolicyFor action:WKNavigationAction,decisionHandler:@escaping(WKNavigationActionPolicy)->Void) {
        decisionHandler(action.request.url == current && action.targetFrame?.isMainFrame == true ? .allow : .cancel)
    }
    func webView(_ webView:WKWebView,didFinish navigation:WKNavigation!) {
        if current == view.url && current.path == "/Lobby.html" {refresh()}
    }
    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
        start("系统已释放游戏内存，请重新进入地图。")
    }
    private func refresh() {
        catalog["selection"] = selection
        catalog["skinIndex"] = skin
        catalog["useOverrides"] = overrides
        if let data = try? JSONSerialization.data(withJSONObject:catalog) {
            js("window.populate?.("+String(decoding:data,as:UTF8.self)+")")
        }
        catalog["message"] = ""
    }
    func photoResult(_ result:String) { js("window.wallpaperChanged?.(\(photoExists),'\(result)')") }
    func userContentController(_ controller:WKUserContentController,didReceive message:WKScriptMessage) {
        guard message.frameInfo.isMainFrame, message.frameInfo.request.url?.path == current.path,
              let value = message.body as? String else { return }
        let parts = value.split(separator:":",maxSplits:1)
        let arg = parts.count == 2 ? String(parts[1]) : ""
        switch parts.first {
        case "settings","pad":
            guard arg.utf8.count < 16384, let obj = try? JSONSerialization.jsonObject(with:Data(arg.utf8)) as? [String:Any],
                  PropertyListSerialization.propertyList(obj,isValidFor:.binary) else {return}
            prefs.set(obj,forKey:parts.first == "pad" ? "pad" : "game")
            js("window.settingsSaved?.()")
        case "wallpaper":
            if arg == "pick" {pickPhoto?()}
            else if arg == "reset" {
                do {if photoExists {try FileManager.default.removeItem(at:photoURL)}; photoResult("ok")}
                catch {photoResult("error")}
            }
        case "lobby": start()
        case "failed": fail("地图加载失败，请重新选择。")
        case "ready":
            watchdog?.cancel()
            ready = true
            js("window.padReady?.()")
            onReady?()
        case "capture": if ready {captured?(true); js("window.setGameCapture?.(true)")}
        case "release": captured?(false); js("window.setGameCapture?.(false)")
        case "refresh": refresh()
        case "overrides":
            overrides = arg == "on"
            prefs.set(overrides,forKey:"overrides")
        case "skin":
            guard let i = Int(arg), (0..<skinCount).contains(i) else {return}
            skin = i
            prefs.set(i,forKey:"skin")
            js("window.skinSelected(\(i))")
        case "play","console","challenge":
            guard let i = Int(arg), maps.indices.contains(i), current.path == "/Lobby.html" else {return}
            selection = i
            prefs.set(i,forKey:"map")
            var url = URLComponents(string:"gunzlocal://town/GunzWasm.html?server_mode=local")!
            url.queryItems!.append(URLQueryItem(name:"map",value:maps[i]))
            if parts.first == "challenge" { url.queryItems!.append(URLQueryItem(name:"lg",value:"1")) }
            if parts.first == "console" { url.queryItems!.append(URLQueryItem(name:"console",value:"1")) }
            if let target = url.url {navigate(target)}
        default: break
        }
    }
}
