import AppKit
import WebKit

@main @MainActor struct Smoke {
    static func main() throws {
        let app = NSApplication.shared
        setbuf(stdout,nil)
        app.setActivationPolicy(.accessory)
        let suite = "LGgunz.test."+UUID().uuidString
        let prefs = UserDefaults(suiteName:suite)!
        let game = try OfflineGame(root:URL(fileURLWithPath:CommandLine.arguments[1]),prefs:prefs)
        let window = NSWindow(contentRect:NSRect(x:0,y:0,width:1024,height:768),styleMask:[.titled],backing:.buffered,defer:false)
        window.contentView = game.view
        window.center()
        window.ignoresMouseEvents = true
        var step = 0
        var checking = false
        let finish:(Int32)->Void = {status in
            prefs.removePersistentDomain(forName:suite)
            exit(status)
        }
        let controller = game.view.configuration.userContentController
        let monitor = """
        // Keep WASM advancing on a headless Mac where WebKit suspends animation frames.
        if (document.hidden) {
            Object.defineProperty(document,"hidden",{get:()=>false});
            window.requestAnimationFrame = f => setTimeout(()=>f(performance.now()),16);
            window.cancelAnimationFrame = clearTimeout;
        }
        addEventListener('error',e=>{window.smokeError=String(e.message)+' '+e.lineno+' '+e.filename});
        addEventListener('unhandledrejection',e=>{window.smokeError=String(e.reason)});
        """
        controller.addUserScript(WKUserScript(source:monitor,injectionTime:.atDocumentStart,forMainFrameOnly:true))
        game.onError = {print("FAIL",$0);finish(1)}
        game.onReady = {
            print("WASM game ready",step)
            step += 1
        }
        Timer.scheduledTimer(withTimeInterval:0.6,repeats:true) { _ in
            MainActor.assumeIsolated {
                if checking { return }
                checking = true
                game.view.evaluateJavaScript("""
                  (()=>{const el=s=>document.querySelector(s);
                  if(window.smokeError)return 'error '+smokeError;
                  if(el('#maps button') && !el('#play').disabled) return 'lobby';
                  if(el('#pad-hud:not([hidden])')&&window.Module?.HEAPU8 && el('#canvas').width && document.pointerLockElement) {
                      const pos=()=>[Module._PracticeGet(13),Module._PracticeGet(14)];
                      if(!window.startPos) {
                          window.startPos=pos(); window.padDevices(true,true);
                          window.padKey(26,true);window.gameMotion(11,-4);
                          return 'moving';
                      }
                      const [x,y]=pos();
                      const distance=Math.hypot(x-startPos[0],y-startPos[1]);
                      if(distance>1) return 'game '+distance;
                      return 'wait moving from '+startPos;
                  }
                  return 'wait '+location.pathname+' '+el('#status')?.textContent;})()
                """){ result,error in
                    checking=false
                    guard let text=result as? String else {print(error as Any);return}
                    if text.hasPrefix("error"){print(text);finish(2)}
                    if text=="lobby" {
                        if step==0 {
                            game.js("document.getElementById('play').click()")
                            step=1
                        } else if step==3 {
                            game.js("document.querySelectorAll('#maps button')[1].click();document.querySelectorAll('#skinList button')[3].click();document.getElementById('play').click()")
                            step=4
                        } else if step==6 {
                            guard let prefs = UserDefaults(suiteName:suite), prefs.integer(forKey:"skin")==3 && prefs.integer(forKey:"map")==1 else {finish(4);return}
                            print("PASS both maps, skin, lobby, settings, game input")
                            finish(0)
                        }
                    } else if text=="moving" {
                        let dest = URL(fileURLWithPath:CommandLine.arguments[1]).deletingLastPathComponent().appendingPathComponent("play-\(step).png")
                        game.view.takeSnapshot(with:nil) { image,_ in
                            if let image, let data=image.tiffRepresentation, let rep=NSBitmapImageRep(data:data) {
                                try? rep.representation(using:.png,properties:[:])?.write(to:dest)
                            }
                        }
                    } else if text.hasPrefix("game ") && (step==2 || step==5) {
                        print("Movement",text)
                        step += 1
                        game.view.evaluateJavaScript("""
                          (()=>{const fire=document.querySelector('[data-action=UseWeapon]');
                          const before=gunzPrefs.firstPerson;
                          window.padButton(0,true);window.padButton(0,false);window.padKey(26,false);
                          document.getElementById('pad-view').click();
                          document.getElementById('pad-config').click();
                          const ok=window.optionsOpen && before!==gunzPrefs.firstPerson && fire.getBoundingClientRect().width===0;
                          document.getElementById('gz-done').click();
                          return ok && !window.optionsOpen;})()
                        """){ok,err in
                            guard ok as? Bool == true else {print("Controls",ok as Any,err as Any);finish(3);return}
                            game.js("window.webkit.messageHandlers.gameHost.postMessage('lobby')")
                        }
                    } else if text.hasPrefix("wait"){print(text.prefix(100))}
                }
            }
        }
        DispatchQueue.main.asyncAfter(deadline:.now()+90){print("Timeout",step);finish(5)}
        DispatchQueue.main.async {
            window.orderFrontRegardless()
            game.start()
        }
        app.run()
    }
}
