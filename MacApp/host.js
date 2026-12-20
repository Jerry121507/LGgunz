(()=>{
 if(window.LGWeb ? window.LGWeb.lobby || !window.LGWeb.touch : location.pathname==='/Lobby.html') return;
 const report=msg=>window.webkit.messageHandlers.gameHost.postMessage(String(msg));
 window.localGameReady=ok=>{
    if(ok) window.enterPractice?.();
    report(ok?'ready':'failed');
 };
 // Capture is owned by AppKit. Release on loss of focus and reset any held buttons.
 let locked=false;
 const canvas=()=>document.getElementById('canvas');
 Object.defineProperty(document,'pointerLockElement',{get:()=>locked?canvas():null,configurable:true});
 HTMLCanvasElement.prototype.requestPointerLock=function(){
    if(!locked && !window.optionsOpen && this===canvas()) report('capture');
    return Promise.resolve();
 };
 document.exitPointerLock=()=>report('release');
 window.setGameCapture=on=>{
    if(locked===on)return;
    locked=on;
    if(on)canvas().focus({preventScroll:true});
    document.dispatchEvent(new Event('pointerlockchange'));
 };
 window.gameMotion=(x,y)=>{
    if(!locked) return;
    const c=canvas(), r=c.getBoundingClientRect();
    const m=new MouseEvent("mousemove",{bubbles:true,cancelable:true,clientX:r.left+r.width/2,clientY:r.top+r.height/2});
    Object.defineProperties(m,{movementX:{value:x},movementY:{value:y}});
    c.dispatchEvent(m);
 };
 const held=new Map(),buttons=new Set();
 addEventListener('keydown',e=>{if(!window.optionsOpen && !e.metaKey)held.set(e.code,e)},true);
 addEventListener('keyup',e=>held.delete(e.code),true);
 addEventListener('mousedown',e=>{if(e.target===canvas())buttons.add(e.button)},true);
 addEventListener('mouseup',e=>buttons.delete(e.button),true);
 window.clearGameInputs=()=>{
    for(const k of [...held.values()]){
        const up=new KeyboardEvent('keyup',{key:k.key,code:k.code,bubbles:true});
        Object.defineProperty(up,'keyCode',{value:k.keyCode});
        document.dispatchEvent(up);
    }
    for(const button of [...buttons]) canvas()?.dispatchEvent(new MouseEvent('mouseup',{button,bubbles:true}));
    held.clear();buttons.clear();
 };

 try {localStorage.setItem('gunz_launched','1')} catch(e) {}
 document.addEventListener("DOMContentLoaded",()=>{
    document.getElementById('launch-btn')?.click();
    document.getElementById('canvas').focus();
 });
})();
