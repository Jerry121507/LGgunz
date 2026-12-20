// The native hosts and this browser host use the same commands and catalog.
(()=>{
'use strict';
const lobby=!location.pathname.endsWith('/GunzWasm.html');
const touch=matchMedia('(pointer: coarse)').matches;
const $=id=>document.getElementById(id);
const base=window.LGCatalog;
const scope='lggunz:'+new URL('./',location.href).pathname;
const map=new URLSearchParams(location.search).get('map');
const MB=1024*1024;
let prefs={};
try{prefs=JSON.parse(localStorage.getItem(scope))||{}}catch{}
function save(changes){
    const value={...prefs,...changes};
    localStorage.setItem(scope,JSON.stringify(value));
    prefs=value;
}
// Keep large imports on this device. File names never become arbitrary fetch URLs.
const db=new Promise((resolve,reject)=>{
    const req=indexedDB.open(scope,1);
    req.onupgradeneeded=()=>req.result.createObjectStore('files');
    req.onsuccess=()=>resolve(req.result);
    req.onerror=()=>reject(req.error);
});
async function files(method,...args){
    const store=await db;
    return new Promise((resolve,reject)=>{
        const tx=store.transaction('files',method.startsWith('get')?'readonly':'readwrite');
        const req=tx.objectStore('files')[method](...args);
        tx.oncomplete=()=>resolve(req.result);
        tx.onabort=()=>reject(tx.error);
    });
}
let imports=[],background;
async function reload(){
    imports=await files('getAllKeys');
    if(imports.includes('photo')&&!background){
        background=URL.createObjectURL(await files('get','photo'));
        if($('gz-photo'))window.wallpaperChanged(true,'ok');
        else addEventListener('load',()=>window.wallpaperChanged(true,'ok'),{once:true});
    }
}
const names=prefix=>imports.filter(k=>k.startsWith(prefix)).map(k=>k.slice(prefix.length));
function weapons(){
    const files=[...base.weapons.files,...names('weapon/')];
    const choice=['auto','stock','r99',...files].includes(prefs.weapon?.id)?prefs.weapon:{id:'auto'};
    return {files,choice,profiles:prefs.profiles||{}};
}
function maps(){
    return [...base.maps,...names('map/').map(name=>({name,size:prefs.sizes?.[name]||0,external:true}))];
}
function catalog(){
    const data={...base,maps:maps(),weapons:weapons(),useOverrides:prefs.overrides!==false};
    data.overrides=[...new Set([...base.overrides,...names('override/')])];
    data.selection=Math.max(0,data.maps.findIndex(m=>m.name===prefs.map));
    data.skinIndex=Math.max(0,base.skins.findIndex(s=>s.name===prefs.skin));
    return data;
}
window.localSettings={...prefs.settings,wallpaper:false,rateAvailable:true};
window.localMistMask=prefs.mist||base.mist;
window.padPrefs=prefs.pad;
window.localWeapons=weapons();
// The deferred weapon loader can run before IndexedDB has opened.
if(prefs.weapon)window.localWeapons.choice=prefs.weapon;
const loaded=reload().then(()=>Object.assign(window.localWeapons,weapons()));
async function download(path,compressed=false){
    if(base.parts[path]){
        const chunks=await Promise.all(base.parts[path].map(part=>download(part)));
        return new Blob(chunks).arrayBuffer();
    }
    const response=await fetch(path,{mode:'same-origin'});
    if(!response.ok)throw Error('无法载入 '+path+' · HTTP '+response.status);
    if(!compressed)return response.arrayBuffer();
    const stream=response.body.pipeThrough(new DecompressionStream('gzip'));
    return new Response(stream).arrayBuffer();
}
async function readFile(key){
    const file=await files('get',key);
    if(!file)throw Error('请重新导入 '+key);
    return file.arrayBuffer();
}
async function asset(url){
    await loaded;
    if(url==='/weapon-base.mrs')return download('overrides/model_ogz.mrs');
    if(url.startsWith('/weapon-file/')){
        const i=parseInt(url.slice(13),10);
        if(base.weapons.files[i])return download(url.slice(1));
        return readFile('weapon/'+weapons().files[i]);
    }
    if(!url.startsWith('/game-data/'))throw Error('未知资源 '+url);
    const key=decodeURIComponent(url.slice(11));
    if(key===base.base){
        const skin=base.skins.find(s=>s.name===prefs.skin)||base.skins[0];
        const bundle=map?.toLowerCase()==='thunderstruck'?skin.practice:skin.solo;
        if(bundle)return download(bundle,true);
    }
    if(key.startsWith('Maps/')){
        const custom=names('map/').find(n=>key==='Maps/'+n.toLowerCase()+'.mrs');
        if(custom)return readFile('map/'+custom);
        if(base.maps.some(m=>key==='Maps/'+m.name.toLowerCase()+'.mrs'))return download('game-data/'+key);
    }
    if(!base.assets.includes(key))throw Error('缺少资源 '+key);
    if(key==='model_ogz.mrs'&&weapons().choice.id!=='auto'){
        return download((weapons().choice.id==='stock'?'game-data/':'overrides/')+key);
    }
    if(prefs.overrides!==false){
        if(imports.includes('override/'+key))return readFile('override/'+key);
        if(base.overrides.includes(key))return download('overrides/'+key);
    }
    return download('game-data/'+key);
}
async function importWeapon(file){
    await loaded;
    if(!/\.(glb|png|jpe?g)$/i.test(file.name)||weapons().files.includes(file.name))throw Error('文件重名或格式不支持');
    await files('put',file,'weapon/'+file.name);
    await reload();
    return weapons();
}
async function send(body,url){
    await loaded;
    if(url==='/photo'||body==='reset-photo'){
        if(url==='/photo')await files('put',body,'photo');
        else await files('delete','photo');
        if(background)URL.revokeObjectURL(background);
        background=url==='/photo'?URL.createObjectURL(body):null;
        return;
    }
    const [cmd]=body.split(':'), arg=body.slice(cmd.length+1);
    switch(cmd){
    case 'settings':case 'pad':save({[cmd]:JSON.parse(arg)});return;
    case 'refresh':await reload();return catalog();
    case 'skin':save({skin:base.skins[+arg].name});return;
    case 'weapon':{
        const weapon=JSON.parse(arg);
        const profiles={...prefs.profiles};
        if(/\.glb$/i.test(weapon.id))profiles[weapon.id]=weapon;
        save({weapon,profiles});return weapons();
    }
    case 'overrides':save({overrides:arg==='on'});return;
    case 'play':case 'console':{
        const {name}=maps()[+arg];
        save({map:name});return {name,console:cmd==='console'};
    }
    default:throw Error('未知操作 '+cmd);
    }
}
window.LGWeb={lobby,touch,asset,importWeapon,send,catalog:async()=>{await loaded;return catalog()},
    photo:custom=>custom&&background?background:'background.jpg'};

function picker(accept,handle){
    const field=document.createElement('input');
    field.type='file';field.accept=accept;
    field.onchange=async()=>{
        const file=field.files[0];
        if(!file)return;
        try{await handle(file)}
        catch(e){alert('导入失败 · '+e.message)}
    };
    field.click();
}
async function importPack(file){
    if(!file.size||file.size>128*MB)throw Error('单个资源最大 128 MiB');
    const key=base.assets.find(k=>!k.startsWith('Maps/')&&k.split('/').pop().toLowerCase()===file.name.toLowerCase());
    const sig=new DataView(await file.slice(0,4).arrayBuffer()).getUint32(0,true);
    if(key?.endsWith('.ogg')?sig!==0x5367674f:![0x04034b50,0x85840000,0xdfe7a57d].includes(sig))throw Error('请使用兼容的 MRS 或 OGG');
    if(key){
        await files('put',file,'override/'+key);
    }else{
        const name=file.name.replace(/\.mrs$/i,'');
        if(!/^[a-z0-9_-][a-z0-9_ -]{0,30}$/i.test(name)||name.endsWith(' ')||!file.name.toLowerCase().endsWith('.mrs'))throw Error('请检查地图名或资源文件名');
        if(maps().some(m=>m.name.toLowerCase()===name.toLowerCase()))throw Error('已有同名地图');
        await files('put',file,'map/'+name);
        save({sizes:{...prefs.sizes,[name]:file.size}});
    }
    await reload();window.populate(catalog());listFiles();
    if(!$('dialog').open)notify('已导入 · '+file.name);
}
function listFiles(){
    const rows=$('web-files');
    rows.replaceChildren();
    for(const key of imports.filter(k=>k!=='photo')){
        const b=document.createElement('button');
        b.textContent='移除 · '+key.slice(key.indexOf('/')+1);
        b.onclick=async()=>{
            if(!confirm('从当前浏览器移除 '+b.textContent.slice(5)+'？'))return;
            await files('delete',key);
            if(key==='weapon/'+prefs.weapon?.id)save({weapon:{id:'auto'}});
            await reload();window.populate(catalog());listFiles();
        };
        rows.append(b);
    }
}
function setupLobby(){
    $('open').innerHTML='<svg><use href="#folder"/></svg>导入地图<span>＋</span>';
    $('open').onclick=()=>picker('.mrs',importPack);
    $('skinOpen').hidden=$('weaponOpen').hidden=true;
    document.querySelector('.skinHelp').textContent='选择后下次进入地图时生效。要添加新套装，可将文件放入项目的 Skins 目录后重新生成网站。';
    const panel=$('resources');
    panel.querySelector('h3').textContent='本机资源';
    panel.querySelector('p').textContent='可导入 MRS 地图、同名替换包或 OGG 音乐。导入的文件只保存在当前浏览器。';
    panel.insertAdjacentHTML('beforeend','<button id="web-add">＋ 导入资源</button><div id="web-files"></div>');
    $('web-add').onclick=()=>picker('.mrs,.ogg',importPack);
    $('files').addEventListener('click',listFiles);
    $('root').innerHTML='<svg viewBox="0 0 24 24"><path d="M12 3v12m-5-5 5 5 5-5M4 15v5h16v-5"/></svg><span>下载离线包</span>';
    $('root').onclick=null;
    offline($('root'));
}
function setupMist(){
    const note=document.querySelector('.gz-mist-note');
    if(!note)return;
    note.innerHTML='<button type="button">导入透明 PNG</button>　最大 2048 × 2048、2 MB，重进地图生效。';
    const button=note.firstChild;
    button.onclick=()=>picker('image/png',async file=>{
        if(file.type!=='image/png'||file.size>2*MB)throw Error('请选择 2 MB 以内的 PNG');
        const bmp=await createImageBitmap(file);
        const ok=Math.max(bmp.width,bmp.height)<=2048;
        bmp.close();
        if(!ok)throw Error('尺寸超过 2048 × 2048');
        const reader=new FileReader();
        reader.readAsDataURL(file);
        await new Promise((resolve,reject)=>{reader.onload=resolve;reader.onerror=reject});
        save({mist:reader.result.split(',')[1]});button.textContent='已导入';
    });
}
document.addEventListener('DOMContentLoaded',()=>{
    if(lobby)setupLobby();
    else {
        document.title='LGgunz · '+(map||'单人练习');
        if(!touch){
            document.addEventListener('pointerlockerror',()=>{
                if(!document.pointerLockElement && $('win-menu')){
                    $('win-menu').textContent='鼠标未锁定 · 按住左键拖动瞄准　设置 Esc';
                }
            });
            document.addEventListener('pointerlockchange',()=>{
                if($('win-menu'))$('win-menu').textContent='设置   Esc';
            });
        }
    }

    // settings.js attaches its DOMContentLoaded listener after the host.
    setTimeout(()=>{
        setupMist();
        if(!document.fullscreenEnabled)$('gz-fullscreen')?.closest('label')?.setAttribute('hidden','');
    },0);
});
async function offline(button){
    const label=button.querySelector('span');
    const fail=()=>{
        label.textContent='下载离线包';
        button.disabled=false;
        notify('离线包未完成，请检查连接和浏览器可用空间后重试。',true);
    };
    if(!('serviceWorker' in navigator)){
        label.textContent='仅在线可用';
        button.onclick=()=>notify('离线功能需要 HTTPS 或本机 localhost，以及支持离线存储的浏览器。',true);
        return;
    }
    button.disabled=true;
    try{
        const reg=await navigator.serviceWorker.register('sw.js',{updateViaCache:'none'});
        const ready=await navigator.serviceWorker.ready;
        function request(action){
            button.disabled=true;
            const channel=new MessageChannel();
            channel.port1.onmessage=e=>{
                const {done,total,complete,error}=e.data;
                if(error){fail();return}
                if(complete){
                    label.textContent='已可离线玩';
                    button.disabled=false;
                    button.onclick=()=>notify('已保存全部地图和皮肤。断网后用当前浏览器打开同一网址即可。');
                }else if(action==='status'){
                    label.textContent='下载离线包';
                    button.title='约 '+Math.ceil(total/MB)+' MiB，包含所有内置资源';
                    button.disabled=false;
                    button.onclick=()=>request('install');
                }else label.textContent='下载中 '+Math.floor(100*done/total)+'%';
            };
            ready.active.postMessage(action,[channel.port2]);
        }
        request('status');
        navigator.serviceWorker.addEventListener('controllerchange',()=>request('status'));
        if(reg.waiting)notify('有新版本，关闭此网站的所有标签页后重新打开即可更新。');
    }catch{button.onclick=()=>offline(button);fail()}
}
})();
