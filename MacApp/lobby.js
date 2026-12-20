const $ = id => document.getElementById(id);
const send = value => window.webkit.messageHandlers.gameHost.postMessage(value);
const pad = n => String(n).padStart(2,'0');
let catalog, selected = 0, timer;
function notify(text,warning=false){
    clearTimeout(timer);
    $('notice').textContent = text;
    $('notice').hidden = !text;
    if(text) timer=setTimeout(()=>$('notice').hidden=true,warning?9000:2500);
}
function choose(index){
    const map = catalog.maps[index];
    if(!map) return;
    selected=index;
    $('lg-mode').hidden=map.name.toLowerCase()!=='thunderstruck';
    Array.from($('maps').children).forEach((b,i)=>b.setAttribute('aria-pressed',String(i===index)));
    $('maps').children[index].scrollIntoView({block:'nearest'});
    $('play').setAttribute('aria-label','开始练习 · '+map.name);
    showBackground();
}
function showBackground(){
    const map = catalog?.maps[selected];
    $('preview').hidden=true;
    $('preview').removeAttribute('src');
    if(map?.preview && !window.customWallpaper) $('preview').src=window.LGWeb ? map.preview : '/preview/'+selected+'?scan='+Date.now();
}
$('preview').onload=()=>$('preview').hidden=false;
$('preview').onerror=()=>$('preview').hidden=true;
function updateCount(){
    $('count').textContent=$('toggle').checked?catalog.overrides.length+' 项  ›':'已关闭  ›';
}
window.populate = data=>{
    const last=catalog?.maps[selected];
    const previous=last && data.maps.findIndex(m=>m.name===last.name && m.external===last.external);
    catalog=data;
    renderSkins();
    window.renderWeapons?.(data.weapons);
    $('total').textContent=pad(data.maps.length);
    $('maps').replaceChildren();
    data.maps.forEach((map,index)=>{
        const b=document.createElement('button');
        b.innerHTML='<svg><use href="#map"/></svg><strong></strong><span></span>';
        b.querySelector('strong').textContent=map.name;
        b.title=map.name+' · '+(map.size/1048576).toFixed(2)+' MiB';
        b.querySelector('span').textContent=map.external?'外部':'内置';
        b.onclick=()=>choose(index);
        b.ondblclick=()=>$('play').click();
        $('maps').append(b);
    });
    $('toggle').checked=data.useOverrides;
    updateCount();
    $('summary').textContent=data.overrides.length?'检测到 '+data.overrides.length+' 个替换文件':'未检测到替换文件，当前使用内置资源。';
    $('issues').replaceChildren();
    for(const text of [...data.problems.map(p=>'已跳过 · '+p),...data.overrides]){
        let li=document.createElement('li');li.textContent=text;$('issues').append(li);
    }
    $('files').classList.toggle('warn',data.problems.length>0);
    choose(previous>=0?previous:data.selection);
    $('play').disabled=false;
    notify(data.message || (data.problems.length?'已跳过 '+data.problems.length+' 个文件，点「资源替换」查看详情':last&&!$('dialog').open?'地图和皮肤已刷新':''),Boolean(data.message || data.problems.length));
};
$('lg-mode').onclick=()=>{
    if($('play').disabled || $('lg-mode').hidden)return;
    $('play').disabled=true;
    send('challenge:'+selected);
};
$('play').onclick=()=>{$('play').disabled=true;send('play:'+selected)};
$('open').onclick=()=>send('maps');
$('refresh').onclick=()=>send('refresh');
$('root').onclick=()=>send('root');
$('toggle').onchange=()=>{
    updateCount();
    send($('toggle').checked?'overrides:on':'overrides:off');
};
function renderSkins(){
    const list=$('skinList');
    const chosen=catalog.skins[catalog.skinIndex];
    $('skinName').textContent=chosen.name;
    $('skin').title='人物皮肤 · '+chosen.name;
    $('skinCount').textContent=pad(catalog.skins.length);
    $('skinStatus').hidden=true;
    list.replaceChildren();
    catalog.skins.forEach((skin,i)=>{
        const b=document.createElement('button');
        b.innerHTML='<svg><use href="#'+(i?'shirt':'person')+'"/></svg><strong></strong><small></small><svg class="check" viewBox="0 0 24 24"><path d="M4 12l5 5L20 6"/></svg>';
        b.querySelector('strong').textContent=skin.name;
        b.querySelector('small').textContent=skin.kind;
        b.title=skin.name;
        b.setAttribute('aria-pressed',String(i===catalog.skinIndex));
        b.onclick=()=>{
            $('skinStatus').textContent='正在检查皮肤…';
            $('skinStatus').hidden=false;
            send('skin:'+i);
        };
        list.append(b);
    });
}
window.skinRejected=message=>{
    $('skinStatus').textContent=message;
    $('skinStatus').hidden=false;
};
window.skinSelected=i=>{
    catalog.skinIndex=i;
    $('dialog').close();
    renderSkins();
    notify('已选择 · '+catalog.skins[i].name);
    $('play').focus({preventScroll:true});
};
window.refreshWardrobe=()=>{if(catalog && !window.optionsOpen && !$('play').disabled) send('refresh')};
$('skinOpen').onclick=()=>send('skins');
$('skinRefresh').onclick=()=>send('refresh');
for(const id of ['guide','files','skin','weapon']) $(id).onclick=()=>{
    $('help').hidden=id!=='guide';
    $('resources').hidden=id!=='files';
    $('wardrobe').hidden=id!=='skin';
    $('armory').hidden=id!=='weapon';
    $('dialog').showModal();
    if(id==='weapon')window.openWeapons();
    if(id==='skin'){
        $('skinStatus').hidden=true;
        $('skinList').children[catalog.skinIndex]?.focus();
    }
};
$('dialog').onclick=e=>{if(e.target===$('dialog')) $('dialog').close()};
document.addEventListener('keydown',e=>{
    if(window.optionsOpen || !catalog || $('dialog').open || e.metaKey || e.ctrlKey || e.altKey) return;
    if(['ArrowUp','ArrowDown'].includes(e.key)){
        e.preventDefault();
        const n=catalog.maps.length;
        choose((selected+(e.key==='ArrowDown'?1:-1)+n)%n);
        $('maps').children[selected].focus();
    }
    if(e.key==='Enter' && (!e.target.closest('button') || $('maps').contains(e.target))){
        e.preventDefault();$('play').click();
    }
});
