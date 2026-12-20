// Adapt the native host messages used by the shared lobby and settings.
(()=>{
'use strict';
const web=window.LGWeb;
const lobby=web ? web.lobby : location.pathname==='/Lobby.html';
const $=id=>document.getElementById(id);
let queue=Promise.resolve(),ready=false,locked=false,unlocking=false;
window.localFullScreen=false;
const headers={'X-GunZ-Session':window.gunzSession};
async function send(body,url='/host'){
    if(web)return web.send(body,url);
    const reply=await fetch(url,{method:'POST',headers,body});
    const result=await reply.json();
    if(!reply.ok)throw Error(result.error||'本地服务异常');
    return result;
}
const heartbeat=()=>fetch('/alive',{method:'POST',headers}).catch(()=>{});
if(!web)setInterval(heartbeat,20000);
addEventListener('pageshow',e=>{if(e.persisted)location.reload()});
function error(msg){
    if(lobby && window.populate){
        $('play').disabled=false;
        notify(msg,true);
    }else{
        const box=document.createElement('div');
        box.style.cssText='position:fixed;inset:20% 12% auto;padding:24px;background:#191919;color:white;z-index:2147483647;font:16px system-ui';
        box.textContent=msg+'　';
        const a=document.createElement('a');a.textContent='返回大厅';a.href=web?'./':'/Lobby.html';a.style.color='#85d7ff';
        box.append(a);document.body.append(box);
    }
}
async function host(msg){
    const [cmd,arg]=msg.split(':');
    if(cmd==='settings'){await send(msg);window.settingsSaved();return}
    if(cmd==='refresh'){window.populate(await send(msg));return}
    if(cmd==='weapon'){
        try{window.weaponReply(await send(msg),'selected','')}
        catch(e){window.weaponReply(null,'',e.message)}
        return;
    }
    if(cmd==='skin'){
        try{await send(msg);window.skinSelected(Number(arg))}
        catch(e){window.skinRejected(e.message)}
        return;
    }
    if(cmd==='play'||cmd==='console'||cmd==='challenge'){
        const data=await send(cmd==='challenge'?'play:'+arg:msg);
        const query=new URLSearchParams({server_mode:'local',map:data.name});
        if(cmd==='challenge')query.set('lg','1');
        if(data.console)query.set('console','1');
        location.replace((web?'GunzWasm.html?':'/GunzWasm.html?')+query);return;
    }
    if(cmd==='lobby'){location.replace(web?'./':'/Lobby.html');return}
    if(cmd==='failed'){error('地图载入失败，请检查资源。');return}
    if(cmd==='ready'){window.padReady?.();return}
    await send(msg);
}
async function wallpaper(action){
    try{
        if(action==='reset'){await send('reset-photo');window.wallpaperChanged(false,'ok');return}
        const field=document.createElement('input');field.type='file';field.accept='image/png,image/jpeg,image/webp';
        const pick=await new Promise(resolve=>{
            field.onchange=()=>resolve(field.files[0]);field.oncancel=()=>resolve();field.click();
        });
        if(!pick){window.wallpaperChanged(window.customWallpaper,'cancel');return}
        if(pick.size>32*1024*1024)throw Error();
        const bitmap=await createImageBitmap(pick);
        const c=document.createElement('canvas'),s=Math.min(1,4096/Math.max(bitmap.width,bitmap.height));
        c.width=bitmap.width*s;c.height=bitmap.height*s;
        c.getContext('2d').drawImage(bitmap,0,0,c.width,c.height);bitmap.close();
        const file=await new Promise(resolve=>c.toBlob(resolve,'image/jpeg',.91));
        await send(file,'/photo');window.wallpaperChanged(true,'ok');
    }catch{window.wallpaperChanged(window.customWallpaper,'error')}
}
function release(){
    if(document.pointerLockElement){unlocking=true;document.exitPointerLock()}
}
function capture(){
    const c=$('canvas');
    if(!c||!ready||window.optionsOpen||document.pointerLockElement)return;
    c.focus();
    try{c.requestPointerLock()?.catch(()=>{})}catch{}
}
async function importWeapon(){
    const field=document.createElement('input');
    field.type='file';field.accept='.glb,.png,.jpg,.jpeg';
    field.onchange=async()=>{
        const file=field.files[0];if(!file)return;
        try{
            if(!file.size||file.size>32*1024*1024)throw Error();
            if(web){window.weaponReply(await web.importWeapon(file),file.name,'');return}
            const r=await fetch('/weapon-import',{method:'POST',body:file,
                headers:{...headers,'X-Weapon-Name':encodeURIComponent(file.name)}});
            if(!r.ok)throw Error();
            window.weaponReply(await r.json(),file.name,'');
        }catch{window.weaponReply(null,'','导入失败。请检查文件大小、同名文件和写入权限。')}
    };
    field.click();
}
function native(message){
    if(message==='weapon-import'){importWeapon();return}
    if(web?.touch && (message==='capture'||message==='release')){window.setGameCapture?.(message==='capture');return}
    if(message==='release'){release();return}
    if(message==='capture'){capture();return}
    if(message.startsWith('wallpaper:')){wallpaper(message.slice(10));return}
    if(message.startsWith('fullscreen:')){
        const on=message.endsWith(':on');
        const result=on?document.documentElement.requestFullscreen():document.exitFullscreen();
        result.catch(()=>window.setWindowMode(!!document.fullscreenElement));return;
    }
    queue=queue.then(()=>host(message)).catch(e=>error(e.message));
}
window.webkit=window.webkit||{};
window.webkit.messageHandlers={gameHost:{postMessage:native}};
document.addEventListener('fullscreenchange',()=>window.setWindowMode?.(!!document.fullscreenElement));
addEventListener('keydown',e=>{
    if(e.isComposing)return;
    if(e.code==='F2'||(!lobby && e.code==='F3')){
        e.preventDefault();e.stopImmediatePropagation();
        if(!e.repeat){
            if(e.code==='F2')window.togglePractice?.(!!document.pointerLockElement);
            else native('lobby');
        }
    }
},true);
if(lobby){
    document.addEventListener('DOMContentLoaded',()=>{

        (web?web.catalog():fetch('/catalog').then(r=>r.json())).then(data=>{
            window.populate(data);
        }).catch(e=>error(web?e.message:'请关闭游戏窗口，重新运行 Windows 启动器。'));
    });
    addEventListener('focus',()=>window.refreshWardrobe?.());
    return;
}
if(web?.touch)return; // Touch runs the shared iPad host and input handlers.
// The WASM callback consumes every mouse delta, including travel to a menu.
addEventListener('mousemove',e=>{
    if(e.target!==$('canvas')||document.pointerLockElement)return;
    // Allow drag aiming when a browser declines pointer lock.
    if(web && ready && !window.optionsOpen && (e.buttons&1))return;
    e.stopImmediatePropagation();
},true);
addEventListener('contextmenu',e=>{if(e.target===$('canvas'))e.preventDefault()},true);
const held=new Map(),buttons=new Set();
addEventListener('keydown',e=>{if(!window.optionsOpen&&!e.metaKey)held.set(e.code,e)},true);
addEventListener('keyup',e=>held.delete(e.code),true);
addEventListener('mousedown',e=>{if(e.target===$('canvas'))buttons.add(e.button)},true);
addEventListener('mouseup',e=>buttons.delete(e.button),true);
window.clearGameInputs=()=>{
    for(const k of [...held.values()]){
        const up=new KeyboardEvent('keyup',{key:k.key,code:k.code,bubbles:true});
        Object.defineProperty(up,'keyCode',{value:k.keyCode});document.dispatchEvent(up);
    }
    for(const button of buttons)$('canvas')?.dispatchEvent(new MouseEvent('mouseup',{button,bubbles:true}));
    held.clear();buttons.clear();
};
document.addEventListener('pointerlockchange',()=>{
    const now=!!document.pointerLockElement;
    const escaped=locked&&!now&&!unlocking;
    locked=now;unlocking=false;
    if(escaped && ready && !window.optionsOpen && !document.hidden)window.toggleOptions(true);
});
addEventListener('blur',()=>{window.clearGameInputs();release()});
window.localGameReady=ok=>{
    ready=!!ok;
    if(ok)window.enterPractice?.();
    else native('failed');
};
try{localStorage.setItem('gunz_launched','1')}catch{}
document.addEventListener('DOMContentLoaded',()=>{
    $('launch-btn')?.click();$('canvas')?.focus();
    if(!document.getElementById('win-menu')){
        const b=document.createElement('button');b.id='win-menu';b.textContent='设置   Esc';
        b.style.cssText='position:fixed;top:13px;left:50%;transform:translateX(-50%);z-index:10003;border:1px solid #fff4;padding:7px 14px;border-radius:6px;color:white;background:#121212a8;cursor:pointer;font:14px system-ui';
        b.onclick=()=>window.toggleOptions(false);
        document.addEventListener('pointerlockchange',()=>{b.hidden=!!document.pointerLockElement});
        document.body.append(b);
    }
});
})();
