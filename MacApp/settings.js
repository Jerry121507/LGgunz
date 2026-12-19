(() => {
'use strict';
const lobby = location.pathname === '/Lobby.html';
const send = message => window.webkit.messageHandlers.gameHost.postMessage(message);
const byId = id => document.getElementById(id);
const sections = [
    ['appearance','外观','M3 4H21V20H3ZM3 16L9 10L14 15L17 12L21 16M15 8a1 1 0 1 0 2 0a1 1 0 1 0-2 0'],
    ['video','画面','M3 4H21V17H3ZM12 17V21M8 21H16'],
    ['view','视角','M2 12Q12 -3 22 12Q12 27 2 12ZM15 12A3 3 0 1 1 9 12A3 3 0 1 1 15 12Z'],
    ['mouse','鼠标','M5 9a7 7 0 0 1 14 0v6a7 7 0 0 1-14 0ZM12 6v4'],
    ['audio','声音','M3 9H7L12 5V19L7 15H3ZM16 9Q19 12 16 15M19 5Q25 12 19 19'],
    ['keys','按键','M2 5H22V19H2ZM6 10h1m4 0h1m4 0h1M8 14H16'],
    ['aim','准星','M4 12a8 8 0 1 0 16 0a8 8 0 1 0-16 0M12 1V7M12 17V23M1 12H7M17 12H23']
];
sections.push(['console','控制台','M2 4H22V20H2ZM6 9L9 12L6 15M12 15H18']);
const bindings = [
    ['Forward','前进','KeyW'],['Back','后退','KeyS'],['Left','左移','KeyA'],['Right','右移','KeyD'],
    ['Jump','跳跃','Space'],['Defence','格挡','ShiftLeft'],['UseWeapon','攻击','Mouse0'],['UseWeapon2','特殊攻击','Mouse2'],
    ['Reload','换弹','KeyR'],['Score','记分板','Tab'],['PreviousWeapon','上一把武器','KeyQ'],['NextWeapon','下一把武器','KeyE'],
    ['MeleeWeapon','近战武器','Digit1'],['PrimaryWeapon','主武器','Digit2'],['SecondaryWeapon','副武器','Digit3'],
    ['Item1','道具 1','Digit4'],['Item2','道具 2','Digit5'],['Taunt','挑衅','Backquote'],
    ['Bow','鞠躬','Digit6'],['Wave','挥手','Digit7'],['Laugh','大笑','Digit8'],['Cry','哭泣','Digit9'],['Dance','跳舞','Digit0']
];
const labels={Mouse0:'鼠标左键',Mouse1:'鼠标中键',Mouse2:'鼠标右键',Mouse3:'鼠标 4',Mouse4:'鼠标 5',
    Space:'空格',ShiftLeft:'左 Shift',ShiftRight:'右 Shift',ControlLeft:'左 Ctrl',ControlRight:'右 Ctrl',
    AltLeft:'左 ⌥',AltRight:'右 ⌥',ArrowLeft:'←',ArrowRight:'→',ArrowUp:'↑',ArrowDown:'↓',Tab:'Tab',
    Minus:'-',Equal:'=',Backquote:'`',Comma:',',Period:'.',Slash:'/',Semicolon:';',BracketLeft:'[',BracketRight:']',Backslash:'\\'};
const display = key => labels[key] || key.replace(/^(Key|Digit)/,'');
const allowed = key => Object.hasOwn(labels,key) || /^(Key[A-Z]|Digit[0-9])$/.test(key);
const sizes=['auto','800x600','1024x768','1280x720','1280x800','1440x900','1600x900','1680x1050','1920x1080','1920x1200','2560x1440','2560x1600','3840x2160'];
const styles={original:'原版动态',cross:'十字',gap:'空心十字',dot:'圆点',ring:'圆环',hybrid:'环形靶心',off:'关闭'};
const colors=['#72ff9a','#ffffff','#5be5ff','#ffdb62','#ff574c','#f888ff'];
const mapLevels=['原版','中','低','极低','纯白模型'];
const mapNotes=['保留地图原有的纹理和光影。','减少远处的纹理细节。','进一步柔化墙面和地面纹理。','Archetype · 用色块和明暗表现地图。','关闭明暗后，地图表面将呈纯白色。'];
const defaults = {mapQuality:0,whiteShade:true,firstPerson:false,fov:70,gunX:0,gunY:0,gunRoll:0,hideHands:false,frameRate:window.localSettings?.rateAvailable===false?60:120,resolution:'auto',scale:125,fps:false,sensitivity:100,invert:false,music:30,effects:30,
    theme:'#e4e4e4',shape:'original',color:colors[0],size:24,keys:Object.fromEntries(bindings.map(([id,,key])=>[id,key]))};
function validate(s){
    const prefs=structuredClone(defaults);
    for(const k of ['fps','invert','firstPerson','whiteShade','hideHands']) if(typeof s[k]==='boolean') prefs[k]=s[k];
    for(const [k,min,max] of [['mapQuality',0,mapLevels.length-1],['fov',60,110],['gunX',-20,20],['gunY',-15,15],['gunRoll',-90,90],['scale',50,200],['sensitivity',5,300],['music',0,100],['effects',0,100],['size',6,64]])
        if(Number.isInteger(s[k]) && s[k]>=min && s[k]<=max) prefs[k]=s[k];
    if(s.frameRate===60) prefs.frameRate=60;
    if(sizes.includes(s.resolution)) prefs.resolution=s.resolution;
    if(Object.hasOwn(styles,s.shape)) prefs.shape=s.shape;
    if(/^#[a-f0-9]{6}$/i.test(s.color)) prefs.color=s.color;
    if(typeof s.theme==='string' && /^#[a-f0-9]{6}$/i.test(s.theme)) prefs.theme=s.theme.toLowerCase();
    const keys=Object.keys(prefs.keys).map(id=>s.keys?.[id]);
    if(keys.every(allowed) && new Set(keys).size===keys.length) prefs.keys=Object.fromEntries(bindings.map(([id],i)=>[id,keys[i]]));
    return prefs;
}
const p=window.gunzPrefs=validate(window.localSettings||{});
let practice;
let modal, current=lobby?'appearance':'video', binding=null, ready=false, recapture=false, blockedClick=false;
const formatted = dims=>dims.join(' × ');
function base(){
    if(p.resolution!=='auto') return p.resolution.split('x').map(Number);
    return [innerWidth,Math.min(innerHeight,Math.round(innerWidth*.75))];
}
window.offlineDisplaySize=()=>{
    const [w,h]=base(), fit=Math.min(innerWidth/w,innerHeight/h);
    return [Math.round(w*fit),Math.round(h*fit)];
};
window.offlineResolution=()=>{
    const [w,h]=base();
    const scale=Math.min(4096/w,4096/h,Math.max(640/w,480/h,p.scale/100));
    return [Math.round(w*scale),Math.round(h*scale)];
};
function updateSize(){
    if(!modal) return;
    byId('gz-output').textContent=formatted(offlineResolution());
    const [w,h]=base();
    byId('gz-aspect').textContent=(w/h).toFixed(2)+'∶1';
    if(!lobby){
        const [x,y]=offlineDisplaySize();
        const canvas=byId('canvas');
        if(canvas){
            canvas.style.setProperty('--local-width',x+'px');
            canvas.style.setProperty('--local-height',y+'px');
        }
    }
}
addEventListener('resize',updateSize);
let count=0,last=0;
function frame(){
    count++;
    const now=performance.now();
    if(now-last>=500){
        byId('gz-meter').textContent=Math.round(count*1000/(now-last))+' FPS';
        count=0;last=now;
    }
}
function drawReticle(node,preview){
    const shape=p.shape;
    const art={cross:'<path d="M1 12h22M12 1v22"/>',gap:'<path d="M1 12h7m8 0h7M12 1v7m0 8v7"/>',
        dot:'<circle cx="12" cy="12" r="3" fill="currentColor"/>',ring:'<circle cx="12" cy="12" r="9"/>',
        hybrid:'<circle cx="12" cy="12" r="8"/><path d="M12 0v6m0 12v6M0 12h6m12 0h6"/><circle cx="12" cy="12" r="1" fill="currentColor"/>'};
    node.replaceChildren();
    if(art[shape]) {
        node.innerHTML='<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7">'+art[shape]+'</svg>';
        node.firstChild.style.cssText='display:block;width:'+p.size+'px;height:'+p.size+'px;color:'+p.color+';filter:drop-shadow(0 1px 2px #050914)';
    } else if(preview) node.textContent=shape==='original'?'使用游戏内置的动态准星':'隐藏准星';
}
function syncHUD(){
    window.localReticle=p.shape!=='original';
    if(!ready) return;
    drawReticle(byId('gz-reticle'),false);
    byId('gz-meter').hidden=!p.fps;
    if(p.fps && !window.localFrame){count=0;last=performance.now()}
    window.localFrame=p.fps?frame:null;
}
function applyEngine(rebind){
    if(!ready) return;
    const n=Module._WasmLocalOptions(p.sensitivity,+p.invert,p.music,p.effects,+rebind);
    if(rebind && n!==bindings.length) console.warn('Unexpected binding count',n);
    return n;
}
function applyMapQuality(){
    if(ready) Module._WasmMapQuality(p.mapQuality,+p.whiteShade);
}
function applyView(){
    if(ready) Module._WasmLocalView(+p.firstPerson,p.fov,p.gunX,p.gunY,+p.hideHands,p.gunRoll);
}
function chooseView(firstPerson){
    if(p.firstPerson===firstPerson) return;
    p.firstPerson=firstPerson;
    render();
    save('view');
}
window.enterPractice=()=>{
    ready=true;
    if(new URLSearchParams(location.search).has('console') && !modal.open) window.togglePractice();
    else if(modal.open && current==='console') practice.show();
    applyMapQuality();
    applyView();
    applyEngine(true);
    syncHUD();
    updateSize();
};
function save(type){
    if(['quality','video','all'].includes(type)) applyMapQuality();
    if(type==='view'||type==='all') applyView();
    if(type==='video'||type==='all'){
        if(!lobby) window.dispatchEvent(new Event('resize'));
        updateSize();
    }
    if(['keys','mouse','audio','all'].includes(type)) applyEngine(type==='keys'||type==='all');
    if(['video','aim','all'].includes(type)) syncHUD();
    updateHints();
    if(current!=='console') byId('gz-saved').textContent='保存中…';
    send('settings:'+JSON.stringify(p));
}
window.settingsSaved=()=>{if(current!=='console') byId('gz-saved').textContent='已保存到本机'};
window.setWindowMode=enabled=>{
    window.localFullScreen=enabled;
    const button=byId('gz-fullscreen');
    if(button){button.checked=enabled;button.disabled=false}
    updateSize();
};
function updateHints(){
    if(!lobby) return;
    const key=id=>display(p.keys[id]);
    byId('moveHint').textContent=['Forward','Left','Back','Right'].map(key).join(' ')+' · '+key('Jump');
    byId('reloadHint').textContent=key('Reload');
    byId('attackHint').textContent='点击画面 · '+key('UseWeapon');
}
function releaseBinding(){
    binding=null;
    const active=modal.querySelector('.gz-listen');
    if(active){active.classList.remove('gz-listen');active.textContent=display(p.keys[active.dataset.bind])}
}
function bind(code){
    if(code==='KeyV'){byId('gz-note').textContent='V 用于切换视角，请选择其他按键。Esc 取消。';return}
    if(!allowed(code)){byId('gz-note').textContent='这个按键不可用，请换一个。Esc 取消。';return}
    const old=p.keys[binding],other=Object.keys(p.keys).find(id=>p.keys[id]===code && id!==binding);
    if(other) p.keys[other]=old;
    p.keys[binding]=code;
    releaseBinding();
    for(const button of modal.querySelectorAll('[data-bind]')) button.textContent=display(p.keys[button.dataset.bind]);
    byId('gz-note').textContent=other?'已交换两个动作的按键。':'已更新按键。';
    save('keys');
}
function resumeGame(){
    window.optionsOpen=false;
    blockedClick=false;
    if(!lobby){
        byId('canvas')?.focus({preventScroll:true});
        if(recapture && ready && document.hasFocus()) send('capture');
    }
}
function close(){
    if(document.activeElement===byId('gz-hex')) document.activeElement.blur();
    releaseBinding();
    modal.classList.remove('gz-adjusting');
    if(current==='console' && !lobby) practice.leave();
    modal.close();
    resumeGame();
}
function pauseInputs(wasCaptured=false){
    recapture=wasCaptured||!!document.pointerLockElement;
    window.clearGameInputs?.();
    if(document.pointerLockElement) send('release');
    window.optionsOpen=true;
}
window.toggleOptions=(wasCaptured=false)=>{
    if(!modal) return;
    if(binding){releaseBinding();byId('gz-note').textContent='已取消改键。';return}
    if(modal.open){close();return}
    if(lobby && byId('dialog').open) byId('dialog').close();
    pauseInputs(wasCaptured);
    switchSection(current);
    modal.showModal();
    if(current==='console' && !lobby) practice.show();
    else byId('gz-done').focus({preventScroll:true});
};
window.togglePractice=(wasCaptured=false)=>{
    if(!modal)return;
    if(modal.open && current==='console'){close();return}
    if(modal.open){switchSection('console');return}
    current='console';
    window.toggleOptions(wasCaptured);
};
addEventListener('keydown',e=>{
    if(!modal) return;
    if(!lobby && ready && !modal.open && e.code==='KeyV' && !e.metaKey && !e.ctrlKey &&
       !e.altKey && !e.isComposing && !window.textInputActive && !Object.values(p.keys).includes('KeyV')){
        e.preventDefault();e.stopImmediatePropagation();
        if(!e.repeat) chooseView(!p.firstPerson);
        return;
    }
    if(e.key==='Escape' && (!lobby || modal.open)){
        e.preventDefault();e.stopImmediatePropagation();
        if(!e.repeat) window.toggleOptions();
        return;
    }
    if(!modal.open) return;
    if(!lobby && current==='console' && e.target===byId('gz-command')) practice.key(e);
    if(e.target===byId('gz-hex') && e.key==='Enter'){e.preventDefault();e.target.blur()}
    e.stopImmediatePropagation();
    if(binding){
        e.preventDefault();
        if(!e.repeat && !e.metaKey) bind(e.code);
    }
},true);
addEventListener('keyup',e=>{if(modal?.open)e.stopImmediatePropagation()},true);
addEventListener('mousedown',e=>{
    blockedClick=false;
    if(!binding || e.target.closest('#gz-close, #gz-done, #gz-lobby, #gz-reset, [data-tab]')) return;
    e.stopImmediatePropagation();e.preventDefault();
    blockedClick=true;
    bind('Mouse'+e.button);
},true);
addEventListener('click',e=>{if(blockedClick){blockedClick=false;e.stopImmediatePropagation();e.preventDefault()}},true);
addEventListener('contextmenu',e=>{if(modal?.open)e.preventDefault()},true);
const glyph=path=>'<svg width="18" height="18" viewBox="0 0 24 24" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round" stroke-width="1.7" fill="none"><path d="'+path+'"/></svg>';
function slider(id,label,min,max,step=1){
    return '<label class="gz-row"><span>'+label+'</span><input id="gz-'+id+'" type="range" min="'+min+'" max="'+max+'" step="'+step+'" data-setting="'+id+'"><output id="gz-value-'+id+'"></output></label>';
}
function toggle(id,label){
    return '<label class="gz-row"><span>'+label+'</span><input type="checkbox" class="gz-switch" id="gz-'+id+'" data-setting="'+id+'"></label>';
}
function select(id,label,choices){
    return '<label class="gz-row"><span>'+label+'</span><select id="gz-'+id+'" data-setting="'+id+'">'+Object.entries(choices).map(([v,name])=>'<option value="'+v+'">'+name+'</option>').join('')+'</select></label>';
}
const dimensions=Object.fromEntries(sizes.map(v=>[v,v==='auto'?'跟随窗口':v.replace('x',' × ')]));
const themes = {'#e4e4e4':'银灰','#82baff':'海蓝','#69d9be':'薄荷','#f4be72':'琥珀','#ff8994':'珊瑚','#c5a1ff':'紫藤'};
function applyTheme(){
    const c=p.theme, style=document.documentElement.style;
    const rgb=c.slice(1).match(/../g).map(hex=>parseInt(hex,16)/255);
    const [r,g,b]=rgb.map(n=>n<=.04045?n/12.92:((n+.055)/1.055)**2.4);
    const luminance=.2126*r+.7152*g+.0722*b;
    const ink=luminance>.179?'#080808':'#fff';
    const light=luminance>.48?c:'color-mix(in srgb,'+c+' 43%,white)';
    style.setProperty('--gz-light',light);
    style.setProperty('--gz-ink',ink);
    style.setProperty('--gz-tint',c+'35');
    style.setProperty('--gz-primary',c===defaults.theme?'linear-gradient(115deg,#eee,#bababa)':c);
    for(const chip of document.querySelectorAll('[data-theme]'))
        chip.setAttribute('aria-pressed',String(chip.dataset.theme===c));
    if(byId('gz-hex')) byId('gz-hex').value=c.toUpperCase();
}
window.customWallpaper=!!window.localSettings?.wallpaper;
let importing=false;
function refreshPhoto(){
    const custom=window.customWallpaper;
    const url=custom?'/wallpaper.jpg?v='+Date.now():'/background.jpg';
    if(lobby){
        byId('coast').classList.toggle('custom',custom);
        byId('coast').src=url;
        window.showBackground?.();
    }
    byId('gz-photo').src=url;
    byId('gz-photo-default').disabled=!custom;
    byId('gz-photo-state').textContent=custom?'自定义背景 · 已存入本机':'默认背景 · 海岸';
}
function requestPhoto(action){
    if(importing) return;
    importing=true;
    byId('gz-photo-pick').disabled=byId('gz-photo-default').disabled=byId('gz-reset').disabled=true;
    byId('gz-photo-state').textContent=action==='pick'?'等待导入…':'正在恢复…';
    send('wallpaper:'+action);
}
window.wallpaperChanged=(installed,status)=>{
    importing=false;
    byId('gz-photo-pick').disabled=byId('gz-reset').disabled=false;
    window.customWallpaper=installed;
    refreshPhoto();
    if(status==='error') byId('gz-photo-state').textContent='保存失败，请检查图片和磁盘空间。';
    if(status==='ok') window.settingsSaved();
};
function mountAppearance(){
    byId('gz-photo-pick').onclick=()=>requestPhoto('pick');
    byId('gz-photo-default').onclick=()=>requestPhoto('reset');
    byId('gz-photo').onerror=()=>{
        if(!window.customWallpaper) return;
        window.customWallpaper=false;
        refreshPhoto();
        byId('gz-photo-state').textContent='图片读取失败，已显示默认背景。';
    };
    const chooseTheme=value=>{
        p.theme=value.toLowerCase();
        render();save('appearance');
    };
    for(const chip of modal.querySelectorAll('[data-theme]')) chip.onclick=()=>chooseTheme(chip.dataset.theme);
    const hex=byId('gz-hex');
    hex.onfocus=()=>hex.select();
    hex.onchange=()=>{
        const value=hex.value.trim().replace(/^#/,'');
        if(/^[a-f0-9]{6}$/i.test(value)) chooseTheme('#'+value);
        else hex.value=p.theme.toUpperCase();
    };
    refreshPhoto();
}
function createConsole(){
 const get=k=>Module._PracticeGet(k);
 const fmt=k=>Number(get(k).toFixed(3))+'×';
 const history=[];
 const input=byId('gz-command'),output=byId('gz-log'),stats=byId('gz-stats');
 let cursor=0,draft='',initialized=false;
 function available(){
    return ready && typeof Module!=='undefined' && typeof Module._PracticeGet==='function' && get(1)>0;
 }
 function update(){
    let info='玩家   '+fmt(1)+' 大小   /   '+fmt(2)+' 地速      ·      弹药 '+(get(3)?'无限':'有限');
    if(get(4)>=0) info+='\nBot    '+(get(4)?(get(8)?'佐助':'默认模型')+'   /   '+fmt(5)+' 大小   /   '+(get(6)?fmt(6)+' 地速':'已暂停'):'已关闭')+'      ·      命中 '+get(7);
    stats.textContent=info;
    const bot=get(4);
    byId('gz-ammo').textContent=get(3)?'关闭无限子弹':'开启无限子弹';
    byId('gz-bot').textContent=bot?'隐藏 Bot':'显示 Bot';
    byId('gz-pause').textContent=get(6)?'暂停 Bot':'恢复移动';
    for(const id of ['gz-bot','gz-here','gz-pause']) byId(id).hidden=bot<0;
    byId('gz-pause').disabled=!bot;
 }
 function log(line,error=false){
    const row=document.createElement('div');
    row.textContent=line;
    if(error)row.style.color='#ffbca5';
    output.append(row);
    while(output.childElementCount>55)output.firstChild.remove();
    output.scrollTop=output.scrollHeight;
 }
 function help(){
    log('size 1.2    玩家大小 0.5–2      speed 1.5    玩家地速 0.25–3');
    log('ammo on / off    无限子弹      reset    恢复默认设置');
    if(get(4)>=0){
        log('bot size 0.8    大小 0.5–2      bot speed 0    地速 0–3，0 暂停');
        log('bot here    召回      bot off    隐藏      bot on    显示');
    }
 }
 function set(k,v){
    const r=Module._PracticeSet(k,v);
    if(r===-1)throw Error('仅 Thunderstruck 提供 Bot。');
    if(r===-2)throw Error('附近没有空位，请到开阔处再用 bot here。');
    if(r!==1)throw Error('请等待地图加载完成。');
 }
 function run(raw){
    const cmd=raw.trim().toLowerCase().replace(/^\//,'').replace(/\s+/g,' ');
    if(cmd==='clear'){ output.replaceChildren();return }
    if(cmd==='help'){help();return}
    if(cmd==='status'){update();log(stats.textContent);return}
    if(cmd==='reset'){
        set(1,1);set(2,1);set(3,0);
        if(get(4)>=0){set(5,1);set(6,1);set(4,1)}
        log('已恢复默认大小、地速和有限弹药。');return;
    }
    const parts=cmd.split(' ');
    const bot=parts[0]==='bot';
    if(bot)parts.shift();
    const [key,arg]=parts;
    if(bot && ['on','off','here'].includes(key) && parts.length===1){
        set(4,+(key!=='off'));log(key==='off'?'Bot 已隐藏。':'Bot 已召回。');return;
    }
    if(!bot && ['ammo','infinite'].includes(key)){
        if(parts.length!==2 || !['on','off','1','0'].includes(arg))throw Error('请输入 ammo on 或 ammo off。');
        set(3,+(arg==='on'||arg==='1'));log('无限子弹已'+(get(3)?'开启':'关闭')+'。');return;
    }
    if(key!=='size' && key!=='speed') throw Error('未识别指令。输入 help 查看示例。');
    const size=key==='size', min=size ? .5 : bot ? 0 : .25, max=size?2:3;
    const value=Number(arg), id=(bot?4:0)+(size?1:2);
    if(parts.length!==2 || !/^(?:\d+\.?\d*|\.\d+)$/.test(arg) || value<min || value>max)
        throw Error((bot?'bot ':'')+key+' 需要 '+min+' 到 '+max+' 之间的数字。');
    set(id,value);
    log((bot?'Bot ':'玩家')+(size?'大小':'地速')+'  '+fmt(id)+(value===0?'   已暂停':''));
 }
 let previousInput,active=false,lastPace=1;
 function show(){
    if(!active){previousInput=window.textInputActive;active=true}
    window.textInputActive=true;
    const ok=available();
    for(const el of modal.querySelectorAll('[data-page=console] button,#gz-command,#gz-reset'))el.disabled=!ok;
    if(!ok){stats.textContent='等待地图加载完成…';return}
    if(!initialized){help();initialized=true}
    update();
    input.focus({preventScroll:true});
    output.scrollTop=output.scrollHeight;
 }
 function leave(){
    if(document.activeElement===input)input.blur();
    if(active)window.textInputActive=previousInput;
    active=false;
 }
 function submit(raw){
    const cmd=raw.trim();
    if(!cmd || !available())return;
    if(history.at(-1)!==cmd)history.push(cmd);
    if(history.length>60)history.shift();
    cursor=history.length;draft=input.value='';
    try{run(cmd)}catch(err){log(err.message,true)}
    update();
    input.focus({preventScroll:true});
 }
 function key(e){
    if(e.isComposing || e.keyCode===229)return;
    if(e.key==='Enter'){e.preventDefault();submit(input.value)}
    if(e.key==='ArrowUp'||e.key==='ArrowDown'){
        e.preventDefault();
        if(cursor===history.length)draft=input.value;
        cursor=Math.max(0,Math.min(history.length,cursor+(e.key==='ArrowUp'?-1:1)));
        input.value=history[cursor]??draft;
        input.setSelectionRange(input.value.length,input.value.length);
    }
 }
 byId('gz-run').onclick=()=>submit(input.value);
 byId('gz-help').onclick=()=>submit('help');
 byId('gz-ammo').onclick=()=>submit(get(3)?'ammo off':'ammo on');
 byId('gz-bot').onclick=()=>submit(get(4)?'bot off':'bot on');
 byId('gz-here').onclick=()=>submit('bot here');
 byId('gz-pause').onclick=()=>{
    if(get(6)>0){lastPace=get(6);submit('bot speed 0')}
    else submit('bot speed '+Number(lastPace.toFixed(5)));
 };
 return {show,leave,submit,key};
}

function mount(){
    modal=document.createElement('dialog');
    modal.id='gz-options';
    modal.setAttribute('aria-label','游戏设置');
    modal.innerHTML=`
    <div class="gz-head"><b>游戏设置</b><span id="gz-saved">自动保存到本机</span><button id="gz-close" aria-label="关闭设置">×</button></div>
    <div class="gz-nav">${sections.map(([key,title,path])=>'<button data-tab="'+key+'">'+glyph(path)+title+'</button>').join('')}</div>
    <div class="gz-content">
    <div data-page="console" hidden>
      ${lobby?`
      <div class="gz-start-console">
          <b id="gz-map-title"></b>
          <p>进入地图后即可调整人物大小、地速和弹药。<br>在 Thunderstruck 还可以控制练习 Bot。</p>
          <button id="gz-start-console">进入地图并打开控制台</button>
      </div>`:`
      <div id="gz-stats"></div>
      <div class="gz-tools">
        <button id="gz-ammo">开启无限子弹</button><button id="gz-here">召回 Bot</button>
        <button id="gz-pause">暂停 Bot</button><button id="gz-bot">隐藏 Bot</button>
        <button id="gz-help">指令帮助</button>
      </div>
      <div role="log" id="gz-log" aria-label="指令记录"></div>
      <div class="gz-prompt">
        <input id="gz-command" aria-label="练习指令" placeholder="输入指令，按回车执行" maxlength="80" autocomplete="off" autocapitalize="off" spellcheck="false">
        <button id="gz-run">执行 ↵</button>
      </div>`}
    </div>
    <div data-page="appearance">
        <div class="gz-wall">
            <img id="gz-photo" alt="大厅背景预览">
            <div>
                <b>大厅背景图</b>
                <div id="gz-photo-state" role="status"></div>
                <div class="gz-pick"><button id="gz-photo-pick">选择图片…</button><button id="gz-photo-default">恢复默认图</button></div>
                <small>JPG、PNG、HEIC 或 WebP，最大 64 MB</small>
            </div>
        </div>
        <div class="gz-row"><span>UI 主题色</span>
            ${Object.entries(themes).map(([v,name])=>'<button data-theme="'+v+'" style="background:'+v+'" title="'+name+'" aria-label="'+name+'"></button>').join('')}
        </div>
        <div class="gz-row"><span>自定义颜色</span>
            <input id="gz-hex" aria-label="十六进制颜色" maxlength="7" spellcheck="false">
            <input id="gz-theme" type="color" data-setting="theme" aria-label="打开主题色选择器">
        </div>
    </div>
    <div data-page="video">
        <div class="gz-row gz-map-row"><span>地图画质</span>
            <div class="gz-rates" role="group" aria-label="地图画质">
                ${mapLevels.map((name,i)=>'<button data-map-level="'+i+'" aria-describedby="gz-map-note">'+name+'</button>').join('')}
            </div>
        </div>
        <div class="gz-map-info">
            <span id="gz-map-note" aria-live="polite"></span>
            <label id="gz-shade-row" hidden>白模明暗<input type="checkbox" class="gz-switch" id="gz-whiteShade" data-setting="whiteShade"></label>
        </div>
        ${select('resolution','分辨率',dimensions)}
        ${slider('scale','渲染比例',50,200,5)}
        <div class="gz-row"><span>目标帧率</span>
            <div class="gz-rates" role="group" aria-label="目标帧率">
                <button data-rate="60">60 FPS</button><button data-rate="120">120 FPS</button>
            </div>
        </div>
        <div class="gz-display-switches">${toggle('fullscreen','全屏模式')}${toggle('fps','显示 FPS')}</div>
        <div class="gz-info"><span>实际渲染分辨率</span><b id="gz-output"></b><span id="gz-aspect"></span></div>
    </div>
    <div data-page="view">
        <div class="gz-views" role="group" aria-label="视角模式">
            <button data-view="third">${glyph('M8 3H3V8M16 3H21V8M8 21H3V16M16 21H21V16M15 10A3 3 0 1 1 9 10A3 3 0 1 1 15 10M6 19C6 13 18 13 18 19')}第三人称</button>
            <button data-view="first">${glyph('M4 12A8 8 0 1 0 20 12A8 8 0 1 0 4 12M12 1V7M12 17V23M1 12H7M17 12H23M12 12h.01')}第一人称</button>
        </div>
        ${slider('fov','视野角度 (FOV)',60,110)}
        <div class="gz-grip">
            <div class="gz-grip-head">
                <b>第一人称持枪位置</b>
                <label class="gz-gun-only">只显示枪械<input type="checkbox" class="gz-switch" id="gz-hideHands" data-setting="hideHands"></label>
                <button id="gz-grip-reset">重置位置和角度</button>
            </div>
            ${slider('gunX','水平位置',-20,20)}
            ${slider('gunY','垂直位置',-15,15)}
            ${slider('gunRoll','枪械倾斜角度',-90,90)}
        </div>
        <div class="gz-view-hint"><kbd id="gz-view-key">V</kbd><span>练习中切换视角</span><span id="gz-view-note"></span></div>
    </div>
    <div data-page="mouse">
        ${slider('sensitivity','鼠标灵敏度',5,300)}
        ${toggle('invert','反转 Y 轴')}
        <div class="gz-tip">1.00 倍为原版速度。开启反转后，上移鼠标会向下看。</div>
    </div>
    <div data-page="audio">
        ${slider('music','背景音乐',0,100)}${slider('effects','游戏音效',0,100)}
        <div class="gz-tip">将音量拖到 0% 即可静音。游戏中调整会立即生效。</div>
    </div>
    <div data-page="keys">
      <div id="gz-note">点按键后按下新键或鼠标键。重复绑定会交换按键，Esc 取消。</div>
      <div class="gz-bindings">${bindings.map(([id,name])=>'<div><span>'+name+'</span><button data-bind="'+id+'" aria-label="'+name+'"></button></div>').join('')}</div>
    </div>
    <div data-page="aim">
        <div id="gz-demo"></div>
        ${select('shape','准星样式',styles)}
        <div class="gz-row"><span>准星颜色</span>
        ${colors.map(c=>'<button data-color="'+c+'" style="background:'+c+'" aria-label="'+c+'"></button>').join('')}
        <input id="gz-color" type="color" data-setting="color" aria-label="自选颜色"></div>
        ${slider('size','准星大小',6,64,2)}
    </div>
    </div>
    <div class="gz-actions"><button id="gz-reset">恢复本页默认值</button>
    ${lobby?'':'<button id="gz-lobby">返回大厅</button>'}
    <button id="gz-done">${lobby?'完成':'继续练习'}<span>Esc</span></button></div>`;
    document.body.append(modal);
    mountAppearance();
    if(lobby){
        byId('options').onclick=()=>window.toggleOptions();
        byId('gz-start-console').onclick=()=>{
            if(byId('play').disabled)return;
            close();
            byId('play').disabled=true;
            send('console:'+selected);
        };
    }else{
        practice=createConsole();
        byId('gz-lobby').onclick=()=>send('lobby');
        byId('canvas-container').insertAdjacentHTML('beforeend','<div id="gz-reticle"></div><div id="gz-meter" hidden></div>');
    }
    byId('gz-close').onclick=byId('gz-done').onclick=close;
    modal.oncancel=e=>{e.preventDefault();window.toggleOptions()};
    for(const el of modal.querySelectorAll('[data-tab]')) el.onclick=()=>switchSection(el.dataset.tab);
    for(const el of modal.querySelectorAll('[data-setting]')){
        const key=el.dataset.setting;
        el.addEventListener(el.type==='range'||el.type==='color'?'input':'change',()=>{
            if(key==='fullscreen'){el.disabled=true;send('fullscreen:'+(el.checked?'on':'off'));return}
            p[key]=el.type==='checkbox'?el.checked:el.type==='range'?Number(el.value):el.value;
            render();save(key==='whiteShade'?'quality':current);
        });
    }
    for(const button of modal.querySelectorAll('[data-map-level]')) button.onclick=()=>{
        p.mapQuality=Number(button.dataset.mapLevel);
        render();save('quality');
    };
    for(const button of modal.querySelectorAll('[data-view]'))
        button.onclick=()=>chooseView(button.dataset.view==='first');
    for(const button of modal.querySelectorAll('[data-rate]')) button.onclick=()=>{
        if(p.frameRate===Number(button.dataset.rate)) return;
        p.frameRate=Number(button.dataset.rate);
        render();
        save('frameRate');
    };
    if(window.localSettings?.rateAvailable===false){
        defaults.frameRate=p.frameRate=60;
        const button=modal.querySelector('[data-rate="120"]');
        button.disabled=true;
        button.textContent='暂不支持';
        button.title='当前 WebKit 不支持高刷新率';
        render();
    }
    for(const el of modal.querySelectorAll('[data-color]')) el.onclick=()=>{
        p.color=el.dataset.color;render();save('aim');
    };
    for(const el of modal.querySelectorAll('[data-bind]')) el.onclick=()=>{
        releaseBinding();binding=el.dataset.bind;
        el.textContent='请按键…';el.classList.add('gz-listen');
        byId('gz-note').textContent='正在录入，按 Esc 可取消。';
    };
    byId('gz-grip-reset').onclick=()=>{
        p.gunX=defaults.gunX;
        p.gunY=defaults.gunY;
        p.gunRoll=defaults.gunRoll;
        render();save('view');
    };
    if(!lobby){
        // Keep the native slider under the pointer while revealing the scene.
        const endPreview=()=>modal.classList.remove('gz-adjusting');
        for(const el of modal.querySelectorAll('.gz-grip input[type=range]')){
            el.addEventListener('pointerdown',e=>{
                if(e.button===0 && p.firstPerson) modal.classList.add('gz-adjusting');
            });
        }
        for(const event of ['pointerup','pointercancel','blur'])
            window.addEventListener(event,endPreview,true);
    }
    byId('gz-reset').onclick=()=>{
        if(current==='console'){practice?.submit('reset');return}
        releaseBinding();
        if(current==='appearance' && window.customWallpaper) requestPhoto('reset');
        if(current==='video'){p.frameRate=defaults.frameRate;p.mapQuality=defaults.mapQuality}
        if(current==='view') p.firstPerson=defaults.firstPerson;
        if(current==='keys') p.keys={...defaults.keys};
        for(const el of modal.querySelectorAll('[data-page="'+current+'"] [data-setting]')){
            const key=el.dataset.setting;
            if(key==='fullscreen'){if(window.localFullScreen) send('fullscreen:off')}
            else p[key]=defaults[key];
        }
        switchSection(current);save(current);
    };
    updateHints();switchSection(current);
}
function switchSection(section){
    if(current==='console' && !lobby && section!=='console') practice.leave();
    releaseBinding();current=section;
    const consolePage=section==='console';
    byId('gz-saved').textContent=consolePage?'仅本次练习有效':'自动保存到本机';
    byId('gz-reset').hidden=lobby && consolePage;
    byId('gz-reset').textContent=consolePage?'重置练习参数':'恢复本页默认值';
    byId('gz-note').textContent='点按键后按下新键或鼠标键。重复绑定会交换按键，Esc 取消。';
    for(const el of modal.querySelectorAll('[data-tab]')) el.setAttribute('aria-pressed',String(section===el.dataset.tab));
    for(const el of modal.querySelectorAll('[data-page]')) el.hidden=section!==el.dataset.page;
    modal.querySelector('.gz-content').scrollTop=0;
    if(consolePage){
        if(lobby) byId('gz-map-title').textContent=catalog?.maps[selected]?.name || '练习控制台';
        else if(modal.open) practice.show();
    }
    render();
}
function render(){
    applyTheme();
    for(const button of modal.querySelectorAll('[data-map-level]'))
        button.setAttribute('aria-pressed',String(Number(button.dataset.mapLevel)===p.mapQuality));
    byId('gz-shade-row').hidden=p.mapQuality!==4;
    byId('gz-map-note').textContent=mapNotes[p.mapQuality];
    for(const button of modal.querySelectorAll('[data-view]'))
        button.setAttribute('aria-pressed',String((button.dataset.view==='first')===p.firstPerson));
    byId('gz-view-key').textContent=Object.values(p.keys).includes('KeyV')?'请先在按键页解除 V 的绑定':'V';
    byId('gz-view-note').textContent=!p.firstPerson?'持枪设置仅在第一人称下生效。':
        lobby?'调整位置和角度时，枪口始终朝向准星。':'拖动预览，枪口始终朝向准星。';
    byId('gz-grip-reset').disabled=p.gunX===0 && p.gunY===0 && p.gunRoll===0;
    for(const button of modal.querySelectorAll('[data-rate]'))
        button.setAttribute('aria-pressed',String(Number(button.dataset.rate)===p.frameRate));
    for(const el of modal.querySelectorAll('[data-setting]')){
        const key=el.dataset.setting;
        if(el.type==='checkbox') el.checked=key==='fullscreen'?window.localFullScreen:p[key];
        else el.value=p[key];
        if(el.type==='range'){
            el.style.setProperty('--pos',(el.value-el.min)/(el.max-el.min)*100+'%');
            if(key==='gunRoll'){
                const text=p[key]===0?'0°':(p[key]<0?'左倾 ':'右倾 ')+Math.abs(p[key])+'°';
                byId('gz-value-'+key).textContent=text;
                el.setAttribute('aria-valuetext',text);
                continue;
            }
            if(key==='gunX'||key==='gunY'){
                const side=key==='gunX'?(p[key]<0?'左':'右'):(p[key]<0?'下':'上');
                const text=p[key]===0?'默认':side+' '+Math.abs(p[key])+'%';
                byId('gz-value-'+key).textContent=text;
                el.setAttribute('aria-valuetext',text);
                continue;
            }
            byId('gz-value-'+key).textContent=key==='sensitivity'?(p[key]/100).toFixed(2)+' ×':p[key]+(key==='size'?' px':key==='fov'?'°':'%');
        }
    }
    for(const el of modal.querySelectorAll('[data-bind]')) el.textContent=display(p.keys[el.dataset.bind]);
    const fixed=['original','off'].includes(p.shape);
    for(const el of modal.querySelectorAll('[data-color],#gz-size,#gz-color')){
        el.disabled=fixed;
        if(el.dataset.color) el.setAttribute('aria-pressed',String(p.color===el.dataset.color));
    }
    drawReticle(byId('gz-demo'),true);
    updateSize();
}
document.addEventListener('DOMContentLoaded',mount);
})();
