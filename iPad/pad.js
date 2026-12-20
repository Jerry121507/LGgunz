(() => {
'use strict';
const byId = id => document.getElementById(id);
const send = message => window.webkit.messageHandlers.gameHost.postMessage(message);
if (window.LGWeb && !window.LGWeb.touch) return;
const lobby = window.LGWeb?.lobby ?? (location.pathname === '/Lobby.html');
const defaults = {show:true, look:100, size:100, opacity:68};
const prefs = {...defaults, ...window.padPrefs};

function mountPreferences() {
    if (!window.LGWeb || !document.fullscreenEnabled) byId('gz-fullscreen').closest('label').hidden = true;
    const tab = document.querySelector('[data-tab=mouse]');
    tab.lastChild.textContent = '操控';
    const panel = document.querySelector('[data-page=mouse]');
    const controls = document.createElement('div');
    controls.id = 'pad-options';
    controls.innerHTML = '<label class="gz-row"><span>显示触控按钮</span><input id="pad-show" class="gz-switch" type="checkbox"></label>';
    for (const [name,text,min,max] of [['look','滑动灵敏度',25,250],['size','按钮大小',80,125],['opacity','按钮不透明度',20,100]]) {
        controls.insertAdjacentHTML('beforeend','<label class="gz-row"><span>'+text+'</span><input id="pad-'+name+
            '" type="range" min="'+min+'" max="'+max+'"><output></output></label>');
    }
    controls.insertAdjacentHTML('beforeend','<button id="pad-reset">恢复默认触控布局</button>');
    panel.prepend(controls);
    function update(save) {
        for (const [key,value] of Object.entries(defaults)) {
            const input=byId('pad-'+key);
            if (typeof value === 'boolean') input.checked=prefs[key];
            else {
                input.value=prefs[key];
                input.nextElementSibling.textContent=input.value+'%';
                input.style.setProperty('--pos',(input.value-input.min)/(input.max-input.min)*100+'%');
            }
        }
        const hud=byId('pad-hud');
        if (hud) {
            hud.classList.toggle('pad-compact',!prefs.show);
            hud.style.setProperty('--size',prefs.size/100);
            hud.style.setProperty('--alpha',prefs.opacity/100);
        }
        if (save) send('pad:'+JSON.stringify(prefs));
    }
    controls.oninput=e=>{
        const el=e.target;
        prefs[el.id.slice(4)]=el.type==='checkbox'?el.checked:Number(el.value);
        update(true);
    };
    byId('pad-reset').onclick=()=>{Object.assign(prefs,defaults);update(true)};
    update(false);
}

document.addEventListener('DOMContentLoaded',()=>{
    mountPreferences();
    if (!lobby) return;
    byId('help').querySelector('dl').insertAdjacentHTML('afterbegin',
        '<dt>触屏移动</dt><dd>拖动左侧摇杆</dd><dt>瞄准 · 射击</dt><dd>右侧滑动 · 按住开火并拖动</dd>');
    const hints=byId('help').querySelectorAll('dd');
    hints[hints.length-2].textContent='轻点设置 · 返回大厅';
    hints[hints.length-1].textContent='点刷新 · 开始练习';
    if (window.LGWeb) return;
    document.querySelector('.skinHelp').textContent='轻点选择皮肤，进入地图时生效。';
    document.querySelector('#resources p').textContent='切换随应用打包的武器、界面和音效。地图和人物皮肤可单独选择。';
    byId('toggle').parentElement.lastChild.textContent=' 使用内置替换资源';
});
if (lobby) return;

const canvas=byId('canvas');
const hud=document.createElement('div');
hud.id='pad-hud';
hud.hidden=true;
const icons={
    settings:'M3 6H21M3 12H21M3 18H21M8 3V9M16 9V15M10 15V21',
    view:'M2 12Q12 -3 22 12Q12 27 2 12ZM9 12a3 3 0 1 1 6 0a3 3 0 1 1-6 0',
    UseWeapon:'M4 12a8 8 0 1 1 16 0a8 8 0 1 1-16 0M12 1V7M12 17V23M1 12H7M17 12H23M12 11V13',
    UseWeapon2:'M12 2L21 6V12Q20 18 12 22Q4 18 3 12V6ZM12 6V18',
    Jump:'M4 12L12 4L20 12M12 5V18M6 21H18',
    Reload:'M20 6V12H14M20 12A8 8 0 1 0 18 18',
    NextWeapon:'M3 8H21L16 3M21 16H3L8 21',
    MeleeWeapon:'M4 20L19 5L21 3L20 8L10 18M4 14L10 20',
    PrimaryWeapon:'M2 9H22M5 10V13L3 15M9 10L11 16H14L12 10M17 10V13'
};
const icon=k=>'<svg viewBox="0 0 24 24" aria-hidden="true"><path d="'+icons[k]+'"/></svg>';
const action=(k,label)=>'<button data-action="'+k+'" aria-label="'+label+'">'+icon(k)+'<span>'+label+'</span></button>';
hud.innerHTML='<div id="pad-surface"></div><div id="pad-menu"><button id="pad-config" aria-label="设置">'+icon('settings')+'</button>'+
    '<button id="pad-view" aria-label="切换视角">'+icon('view')+'</button></div>'+
    '<div id="pad-touch"><div id="pad-stick"><i></i></div>'+
    action('UseWeapon','开火')+action('Jump','跳跃')+action('UseWeapon2','副攻')+action('Reload','换弹')+
    action('NextWeapon','切换')+action('MeleeWeapon','近战')+action('PrimaryWeapon','主武器')+'</div>';
document.body.appendChild(hud);
const stick=byId('pad-stick');
const tip=stick.firstElementChild;
const pointers=new Map(), holders=new Map();
let ready=false, suspended=false, keyboard=false, mouse=false;
const playing=()=>ready && !suspended && !window.optionsOpen && !document.hidden;
const special={Escape:27,Space:32,Enter:13,Tab:9,ShiftLeft:16,ShiftRight:16,ControlLeft:17,ControlRight:17,
    AltLeft:18,AltRight:18,ArrowLeft:37,ArrowRight:39,ArrowUp:38,ArrowDown:40,Backquote:192,
    Minus:189,Equal:187,BracketLeft:219,BracketRight:221,Backslash:220,Semicolon:186,Comma:188,Period:190,Slash:191};
const hid={40:'Enter',41:'Escape',43:'Tab',44:'Space',45:'Minus',46:'Equal',47:'BracketLeft',48:'BracketRight',
    49:'Backslash',51:'Semicolon',53:'Backquote',54:'Comma',55:'Period',56:'Slash',79:'ArrowRight',80:'ArrowLeft',
    81:'ArrowDown',82:'ArrowUp',224:'ControlLeft',225:'ShiftLeft',226:'AltLeft',228:'ControlRight',229:'ShiftRight',230:'AltRight'};
for (let i=0;i<26;i++) hid[i+4]='Key'+String.fromCharCode(65+i);
for (let i=0;i<10;i++) hid[i+30]='Digit'+(i+1)%10;

function emit(code,down) {
    if (code.startsWith('Mouse')) {
        const button=Number(code.slice(5));
        canvas.dispatchEvent(new MouseEvent(down?'mousedown':'mouseup',{bubbles:true,cancelable:true,
            button,buttons:down?[1,4,2,8,16][button]:0,clientX:innerWidth/2,clientY:innerHeight/2}));
        return;
    }
    const keyCode=special[code]||code.charCodeAt(code.length-1);
    const key=code==='Space'?' ':special[code]?code:code.slice(-1).toLowerCase();
    const event=new KeyboardEvent(down?'keydown':'keyup',{code,key,bubbles:true,cancelable:true});
    Object.defineProperties(event,{keyCode:{value:keyCode},which:{value:keyCode}});
    canvas.dispatchEvent(event);
}
// Keep each physical/touch source independent, including duplicate bindings.
function hold(source,code,down) {
    if (!code || (down && !playing())) return;
    const set=holders.get(code)||new Set();
    if (down) {
        if (set.has(source)) return;
        set.add(source); holders.set(code,set);
        if (set.size===1) emit(code,true);
    } else if (set.delete(source) && !set.size) {
        holders.delete(code); emit(code,false);
    }
}
const clearDesktop=window.clearGameInputs;
window.clearGameInputs=()=>{
    pointers.clear();
    holders.clear();
    tip.style.transform='';
    hud.querySelectorAll('.pressed').forEach(el=>el.classList.remove('pressed'));
    clearDesktop();
};
window.padDevices=(keys,pointer)=>{keyboard=keys;mouse=pointer};
window.padKey=(id,down)=>hold('key'+id,hid[id],down);
window.padButton=(id,down)=>hold('mouse'+id,'Mouse'+id,down);
window.padWheel=delta=>{
    if (playing()) canvas.dispatchEvent(new WheelEvent('wheel',{deltaY:delta*3,bubbles:true,cancelable:true}));
};
// In game, raw device input replaces the same trusted events from WebKit.
for(const type of ['keydown','keyup','mousedown','mouseup','mousemove','wheel','contextmenu']){
    addEventListener(type,e=>{
        if (!playing() || !e.isTrusted || e.target.closest?.('#pad-menu')) return;
        if (type.startsWith('key') ? keyboard && !e.metaKey : mouse || e.target===canvas) {
            e.preventDefault();e.stopImmediatePropagation();
        }
    },{capture:true,passive:false});
}
function capture(){
    if (playing()) {window.setGameCapture(true);send('capture')}
}
window.padReady=()=>{ready=true;hud.hidden=false;capture()};
window.padSuspend=()=>{
    suspended=true;window.clearGameInputs();window.setGameCapture(false);send('release');
};
window.padResume=()=>{suspended=false;capture()};
document.addEventListener('visibilitychange',()=>document.hidden?window.padSuspend():window.padResume());
addEventListener('pagehide',window.padSuspend);
addEventListener('resize',()=>window.clearGameInputs());
addEventListener('blur',()=>window.clearGameInputs());
addEventListener('focus',capture);
byId('pad-config').onclick=()=>window.toggleOptions(true);
byId('pad-view').onclick=()=>document.querySelector(gunzPrefs.firstPerson?'[data-view=third]':'[data-view=first]').click();
document.addEventListener('DOMContentLoaded',()=>{
    const options=byId('gz-options');
    new MutationObserver(()=>{
        hud.hidden=!ready||options.open;
        if (!options.open) capture();
    }).observe(options,{attributes:true,attributeFilter:['open']});
});
function moveStick(p,e) {
    const x=e.clientX-p.x,y=e.clientY-p.y;
    const d=Math.hypot(x,y),r=stick.clientWidth*.35;
    const scale=Math.min(1,r/Math.max(1,d));
    tip.style.transform='translate('+x*scale+'px,'+y*scale+'px)';
    for (const [action,v] of [['Left',-x],['Right',x],['Forward',-y],['Back',y]]) {
        hold('stick',gunzPrefs.keys[action],d>r*.21 && v>d*.39);
    }
}
function aim(p,e) {
    const factor=prefs.look*.025;
    const x=(e.clientX-p.x)*factor+p.fx, y=(e.clientY-p.y)*factor+p.fy;
    p.fx=x-Math.trunc(x);p.fy=y-Math.trunc(y);
    p.x=e.clientX;p.y=e.clientY;
    window.gameMotion(Math.trunc(x),Math.trunc(y));
}
hud.addEventListener('pointerdown',e=>{
    if (!playing() || e.pointerType==='mouse' || e.target.closest('#pad-menu')) return;
    e.preventDefault();
    const el=e.target.closest('[data-action],#pad-stick,#pad-surface');
    if (!el || (el===stick && [...pointers.values()].some(p=>p.el===stick))) return;
    const id=e.pointerId;
    const p={el,x:e.clientX,y:e.clientY,fx:0,fy:0,code:gunzPrefs.keys[el.dataset.action]};
    hud.setPointerCapture(id);
    pointers.set(id,p);
    el.classList.add('pressed');
    if (el===stick) {
        const r=stick.getBoundingClientRect();
        p.x=r.x+r.width/2; p.y=r.y+r.height/2;
        moveStick(p,e);
    } else if (p.code) hold(id,p.code,true);
});
hud.addEventListener('pointermove',e=>{
    const p=pointers.get(e.pointerId);
    if (!p || !playing()) return;
    if (p.el===stick) moveStick(p,e);
    else if (!p.code || p.el.dataset.action==='UseWeapon') aim(p,e);
});
function end(e) {
    const p=pointers.get(e.pointerId);
    if (!p) return;
    pointers.delete(e.pointerId);
    if (![...pointers.values()].some(q=>q.el===p.el)) p.el.classList.remove('pressed');
    if (p.el===stick) {
        tip.style.transform='';
        for (const dir of ['Left','Right','Forward','Back']) hold('stick',gunzPrefs.keys[dir],false);
    } else if (p.code) hold(e.pointerId,p.code,false);
}
for (const type of ['pointerup','pointercancel','lostpointercapture']) hud.addEventListener(type,end);
})();
