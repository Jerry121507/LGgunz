import UIKit
import WebKit
import GameController
import PhotosUI

#if SWIFT_PACKAGE
import SwiftUI

@main struct PlaygroundApp: App {
    var body: some Scene {
        WindowGroup { GameScreen().ignoresSafeArea().statusBarHidden(true) }
    }
}

struct GameScreen: UIViewControllerRepresentable {
    @Environment(\.scenePhase) private var phase
    func makeUIViewController(context:Context) -> GameControllerView { GameControllerView() }
    func updateUIViewController(_ controller:GameControllerView,context:Context) {
        controller.loadViewIfNeeded()
        controller.setActive(phase == .active)
    }
}
#else
@main final class App: UIResponder, UIApplicationDelegate {
    func application(_ application: UIApplication, configurationForConnecting session: UISceneSession,
                     options: UIScene.ConnectionOptions) -> UISceneConfiguration {
        let config = UISceneConfiguration(name:nil, sessionRole:session.role)
        config.delegateClass = GameScene.self
        return config
    }
}

final class GameScene: UIResponder, UIWindowSceneDelegate {
    var window: UIWindow?
    private let game = GameControllerView()
    func scene(_ scene:UIScene,willConnectTo session:UISceneSession,options connectionOptions:UIScene.ConnectionOptions) {
        guard let scene = scene as? UIWindowScene else {return}
        let win = UIWindow(windowScene:scene)
        window = win
        win.rootViewController = game
        win.makeKeyAndVisible()
    }
    func sceneWillResignActive(_ scene:UIScene) {game.setActive(false)}
    func sceneDidBecomeActive(_ scene:UIScene) {game.setActive(true)}
}

#endif

final class GameControllerView: UIViewController, PHPickerViewControllerDelegate {
    private var game: OfflineGame?
    private var active = false
    private var capture = false
    private var dx: Float = 0
    private var dy: Float = 0
    private var clock: CADisplayLink?
    override var prefersStatusBarHidden:Bool {true}
    override var prefersHomeIndicatorAutoHidden:Bool {capture}
    override var preferredScreenEdgesDeferringSystemGestures:UIRectEdge { capture ? .all : [] }
    override var prefersPointerLocked:Bool {active && capture && !GCMouse.mice().isEmpty}

    override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = .black
        do {
            #if SWIFT_PACKAGE
            let resources = Bundle.module
            #else
            let resources = Bundle.main
            #endif
            let session = try OfflineGame(root:(resources.resourceURL ?? resources.bundleURL).appendingPathComponent("Site"),
                highRate:(view.window?.windowScene?.screen ?? UIScreen.main).maximumFramesPerSecond >= 120)
            game = session
            let web = session.view!
            web.frame = view.bounds
            web.autoresizingMask = [.flexibleWidth,.flexibleHeight]
            web.isOpaque = false
            web.isMultipleTouchEnabled = true
            web.scrollView.isMultipleTouchEnabled = true
            web.scrollView.contentInsetAdjustmentBehavior = .never
            web.scrollView.bounces = false
            web.scrollView.pinchGestureRecognizer?.isEnabled = false
            view.addSubview(web)
            session.captured = { [weak self] value in self?.setCapture(value) }
            session.pickPhoto = { [weak self] in self?.choosePhoto() }
            for event in [Notification.Name.GCMouseDidConnect, .GCMouseDidDisconnect, .GCKeyboardDidConnect, .GCKeyboardDidDisconnect] {
                NotificationCenter.default.addObserver(self,selector:#selector(devicesChanged),name:event,object:nil)
            }
            let display = CADisplayLink(target:self,selector:#selector(flushMotion))
            display.isPaused = true
            display.add(to:.main,forMode:.common)
            clock = display
            session.start()
        } catch {
            let status = UILabel(frame:view.bounds)
            status.autoresizingMask = [.flexibleWidth,.flexibleHeight]
            status.textColor = .white
            status.textAlignment = .center
            status.text = "离线资源不完整，请重新安装。"
            view.addSubview(status)
        }
    }

    private func setCapture(_ on:Bool) {
        capture = on && active
        dx = 0; dy = 0
        clock?.isPaused = !prefersPointerLocked
        setNeedsUpdateOfPrefersPointerLocked()
        setNeedsUpdateOfScreenEdgesDeferringSystemGestures()
        setNeedsUpdateOfHomeIndicatorAutoHidden()
        if capture { syncDevices() }
    }
    func setActive(_ on:Bool) {
        guard active != on else {return}
        active = on
        if on {
            devicesChanged()
            game?.js("window.padResume?.()")
        } else {
            setCapture(false)
            game?.js("window.padSuspend?.()")
        }
    }
    private func syncDevices() {
        game?.js("window.padDevices?.(\(GCKeyboard.coalesced != nil),\(!GCMouse.mice().isEmpty))")
    }
    @objc private func devicesChanged() {
        game?.js("window.clearGameInputs?.()")
        setCapture(capture)
        guard active else { return }
        syncDevices()
        if let keyboard = GCKeyboard.coalesced {
            keyboard.handlerQueue = .main
            keyboard.keyboardInput?.keyChangedHandler = { [weak self] _,_,code,down in
                guard let self, self.capture else {return}
                self.game?.js("window.padKey?.(\(code.rawValue),\(down))")
            }
        }
        for mouse in GCMouse.mice() {
            mouse.handlerQueue = .main
            guard let input = mouse.mouseInput else {continue}
            input.mouseMovedHandler = { [weak self] _,x,y in
                guard let self, self.capture else {return}
                self.dx += x
                self.dy -= y
            }
            let buttons: [GCControllerButtonInput?] = [input.leftButton,input.middleButton,input.rightButton]
                + Array((input.auxiliaryButtons ?? []).prefix(2))
            for (index,button) in buttons.enumerated() {
                button?.pressedChangedHandler = { [weak self] _,_,down in
                    guard let self, self.capture else {return}
                    self.game?.js("window.padButton?.(\(index),\(down))")
                }
            }
            input.scroll.yAxis.valueChangedHandler = { [weak self] _,y in
                guard let self, self.capture, y != 0 else {return}
                self.game?.js("window.padWheel?.(\(y > 0 ? -1 : 1))")
            }
        }
    }
    @objc private func flushMotion() {
        guard capture, dx != 0 || dy != 0 else {return}
        game?.js("window.gameMotion?.(\(dx),\(dy))")
        dx = 0; dy = 0
    }
    private func choosePhoto() {
        var config = PHPickerConfiguration()
        config.filter = .images
        config.selectionLimit = 1
        let picker = PHPickerViewController(configuration:config)
        picker.delegate = self
        present(picker,animated:true)
    }
    func picker(_ picker:PHPickerViewController,didFinishPicking results:[PHPickerResult]) {
        picker.dismiss(animated:true)
        guard let provider = results.first?.itemProvider else {game?.photoResult("cancel"); return}
        provider.loadObject(ofClass:UIImage.self) { [weak self] result,_ in
            DispatchQueue.main.async {
                guard let game = self?.game else {return}
                guard let image = result as? UIImage,
                      let thumb = image.preparingThumbnail(of:CGSize(width:3072,height:3072)),
                      let data = thumb.jpegData(compressionQuality:0.9) else {game.photoResult("error"); return}
                do {
                    try FileManager.default.createDirectory(at:game.photoURL.deletingLastPathComponent(),withIntermediateDirectories:true)
                    try data.write(to:game.photoURL,options:.atomic)
                    game.photoResult("ok")
                } catch {game.photoResult("error")}
            }
        }
    }
}
