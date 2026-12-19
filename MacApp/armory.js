(() => {
'use strict';
// In-game only. The engine is authoritative for the slot, ammo and equip result.
const menu=document.createElement('dialog');
menu.id='gz-armory';
menu.setAttribute('aria-labelledby','gz-armory-title');
const el=id=>menu.querySelector('#gz-'+id);
let timer, resume;
const icon=path=>'<svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="'+path+'"/></svg>';
const artwork=()=>`<svg aria-hidden="true" viewBox="0 0 760 244" xmlns="http://www.w3.org/2000/svg">
<defs>
 <linearGradient id="ga-steel" x2="0" y2="1">
 <stop stop-color="#bec4c7"/><stop offset=".1" stop-color="#656d70"/><stop offset=".25" stop-color="#353c41"/><stop offset=".6" stop-color="#14191e"/><stop offset=".86" stop-color="#33383b"/><stop offset="1" stop-color="#090e11"/></linearGradient>
 <linearGradient id="ga-box" x2=".28" y2="1">
 <stop stop-color="#838b8f"/><stop offset=".08" stop-color="#43494c"/><stop offset=".63" stop-color="#30373a"/><stop offset="1" stop-color="#111519"/></linearGradient>
 <linearGradient id="ga-walnut" x2=".06" y2=".95">
 <stop stop-color="#f8c492"/><stop offset=".15" stop-color="#bb6738"/><stop offset=".36" stop-color="#884225"/><stop offset=".65" stop-color="#67321e"/><stop offset=".88" stop-color="#a6562a"/><stop offset="1" stop-color="#482319"/></linearGradient>
 <linearGradient id="ga-brass" x2="1" y2="0"><stop stop-color="#603911"/><stop offset=".45" stop-color="#ffd680"/><stop offset=".78" stop-color="#b48338"/><stop offset="1" stop-color="#392012"/></linearGradient>
 <pattern id="ga-flutes" width="12" height="14" patternUnits="userSpaceOnUse"><rect width="7" height="14" rx="3" fill="#141619" stroke="#7c8384" stroke-width=".8"/></pattern>
 <pattern id="ga-ribs" width="80" height="13" patternUnits="userSpaceOnUse"><path d="M0 2H80" stroke="#0c1012" stroke-width="5"/><path d="M0 6H80" stroke="#6b7172" stroke-width="2"/></pattern>
 <pattern id="ga-belt" width="10" height="36" patternUnits="userSpaceOnUse"><path d="M2 5L5 0 9 5V34H2Z" fill="url(#ga-brass)"/><path d="M0 15H10V21H0Z" fill="url(#ga-steel)"/></pattern>
</defs>
<g stroke="#0e1013" stroke-width="2" stroke-linejoin="round">
 <path d="M535 83L614 85Q660 84 718 73L739 76 744 158 728 161 615 119 552 114Z" fill="url(#ga-walnut)"/>
 <path d="M549 91Q653 105 730 81M579 100Q649 97 735 140M623 103Q697 109 725 138M645 106Q679 104 708 96M714 152L640 125" fill="none" stroke="#d48b4e" opacity=".48"/>
 <path d="M736 73L747 77 752 159 741 164 733 160Z" fill="url(#ga-box)"/>
 <path d="M564 81H579L581 121H567Z" fill="url(#ga-steel)"/>
 <path d="M461 123H537L528 140H474L465 159H424L412 122" fill="none" stroke-width="7"/>
 <path d="M446 127Q460 142 449 150" fill="none" stroke="#101214" stroke-width="6"/>
 <path d="M476 131L517 132 508 147 535 204 498 214 471 148Z" fill="url(#ga-walnut)"/>
 <path d="M489 145L514 201M497 148L522 201M481 148L507 205" stroke="#512413" fill="none"/>
 <path d="M496 209L536 200 539 209 498 217Z" fill="url(#ga-box)"/>
 <path d="M14 78H289V97H14Z" fill="url(#ga-steel)"/>
 <path d="M6 75H46L54 99H6Z" fill="url(#ga-steel)"/>
 <path d="M11 76V97M40 77V97M59 78V97M66 79V96M119 78V97M126 78V97" stroke-width="4"/>
 <path d="M77 99V49L87 47 93 57V67L110 79 105 101Z" fill="url(#ga-box)"/>
 <path d="M82 64V53H88V64Z" fill="#101214"/>
 <path d="M96 98L322 191 319 199 92 111Z" fill="url(#ga-box)"/>
 <path d="M97 105L334 158 332 168 96 114Z" fill="url(#ga-steel)"/>
 <path d="M310 186L328 186 329 196 316 200ZM326 153H339V169H330Z" fill="#292e32"/>
 <circle cx="97" cy="106" r="8" fill="#687076"/>
 <path d="M159 95H322V114L173 111 159 105Z" fill="url(#ga-steel)"/>
 <path d="M174 70H320V104H177Z" fill="url(#ga-box)"/>
 <path d="M185 70H254V95H185Z" fill="url(#ga-flutes)" stroke="none"/>
 <path d="M205 94L329 89 355 117 333 134 216 123 206 110Z" fill="url(#ga-walnut)"/>
 <path d="M216 109Q250 92 300 108T333 114M215 115L311 126M237 111Q255 103 279 113T324 122" fill="none" stroke="#e9a364" opacity=".6"/>
 <path d="M196 91H210L218 124 204 121 198 116ZM305 68H321V132H307Z" fill="url(#ga-steel)"/>
 <path d="M331 115L427 116 425 223Q388 233 338 224Z" fill="url(#ga-box)" stroke-width="4"/>
 <rect x="344" y="146" width="72" height="69" rx="5" fill="url(#ga-ribs)"/>
 <path d="M328 122H432V138H330Z" fill="url(#ga-steel)"/>
 <path d="M302 66L334 57H519L546 73 565 77V118L539 132H317L301 108Z" fill="url(#ga-box)"/>
 <path d="M308 71H545V85H306Z" fill="url(#ga-steel)"/>
 <path d="M331 59L344 47H506L527 61 533 71H321Z" fill="url(#ga-steel)"/>
 <path d="M371 52V18L382 10H463L473 18V51H460V25H384V53Z" fill="url(#ga-box)"/>
 <path d="M384 11H459V24H384Z" fill="url(#ga-steel)"/>
 <path d="M496 49V38H517V49L526 57H501Z" fill="url(#ga-box)"/>
 <path d="M338 89H425V102H338Z" fill="#101419"/>
 <path d="M441 91H535V110H441Z" fill="url(#ga-steel)"/>
 <path d="M476 94H529V102H476Z" fill="#101318"/>
 <path d="M395 92L462 111 459 119 393 99Z" fill="#717678"/>
 <circle cx="399" cy="96" r="9" fill="url(#ga-box)"/>
 <g fill="#898c89"><circle cx="327" cy="100" r="4"/><circle cx="547" cy="94" r="4"/><circle cx="432" cy="119" r="3"/><circle cx="227" cy="102" r="3"/><circle cx="588" cy="102" r="3"/></g>
 <g transform="translate(294 95) rotate(-8)"><rect width="92" height="36" fill="url(#ga-belt)" stroke="none"/></g>
 <path d="M298 128L387 116" stroke="#cf973f" stroke-width="3"/>
 <path d="M306 68H530M334 61H521M420 86H550M601 88L659 86" stroke="#d3d9d9" stroke-width="1" opacity=".55"/>
</g></svg>
`;
function mount(){
    menu.innerHTML=`
    <div class="ga-head"><h2 id="gz-armory-title">枪械选择</h2><span>ARMORY</span>
      <button id="gz-dismiss" aria-label="关闭枪械选择">${icon('M5 5L19 19M19 5L5 19')}</button></div>
    <div class="ga-layout" id="gz-stock">
      <button id="gz-machine" aria-labelledby="gz-gun-name gz-in-hand">
        <span class="ga-label">机枪 <i></i> 全自动</span>
        <span class="ga-status" id="gz-in-hand"></span>
        <strong id="gz-gun-name"></strong>
        <span class="ga-art">${artwork()}</span>
        <span class="ga-ammo"><span>弹匣 <b id="gz-rounds"></b></span>
          <span class="ga-track"><i></i></span><span>备弹 <b id="gz-reserve"></b></span></span>
      </button>
      <div class="ga-side">
        <h3>枪械属性</h3>
        <dl>
          <div><dt>${icon('M12 2V7M12 17V22M2 12H7M17 12H22M20 12A8 8 0 1 1 4 12A8 8 0 1 1 20 12ZM12 12h.1')}基础伤害</dt><dd id="gz-damage"></dd></div>
          <div><dt>${icon('M2 17a10 10 0 0 1 20 0M12 16l5-8M5 14h1M12 7v1M18 14h1')}射速</dt><dd><b id="gz-rpm"></b> <small>发 / 分</small></dd></div>
          <div><dt>${icon('M5 3h12l1 7 3 9-10 2-4-10zM6 7h11M10 17l9-2')}弹匣容量</dt><dd><b id="gz-capacity"></b> <small>发</small></dd></div>
        </dl>
      </div>
    </div>
    <p id="gz-empty" role="status" hidden>当前无法使用机枪</p>
    <div class="ga-foot"><button id="gz-armory-back"><kbd>Esc</kbd> 返回练习</button>
      <span id="gz-equip-note" role="status"></span>
      <button id="gz-equip"><span></span><kbd>↵</kbd></button></div>`;
    document.body.append(menu);
    el('dismiss').onclick=el('armory-back').onclick=close;
    menu.oncancel=e=>{e.preventDefault();close()};
    el('machine').onclick=el('equip').onclick=equip;
}
window.gzMachineGun=(name,damage,delay,capacity,rounds,reserve,active)=>{
    if(!menu.isConnected) return;
    el('gun-name').textContent=name;
    el('damage').textContent=damage;
    el('rpm').textContent=delay>0?Math.round(60000/delay):'—';
    el('capacity').textContent=capacity;
    el('rounds').textContent=rounds;
    el('reserve').textContent=reserve;
    menu.style.setProperty('--ammo',(capacity>0?Math.min(1,Math.max(0,rounds/capacity)):0)*100+'%');
    el('in-hand').textContent=active?'✓ 已装备':'可装备';
    el('machine').setAttribute('aria-pressed',String(!!active));
    el('equip').querySelector('span').textContent=active?'继续练习':'装备机枪';
};
function refresh(){
    const state=Module._WasmLocalMachineGun(0);
    el('stock').hidden=!state;
    el('empty').hidden=!!state;
    el('equip').hidden=!state;
    return state;
}
function equip(){
    if(!menu.open || el('equip').hidden) return;
    if(Module._WasmLocalMachineGun(1)===2) return close();
    if(refresh()) el('equip-note').textContent='等待动作结束…';
}
function close(){
    if(!menu.open) return;
    clearInterval(timer);
    menu.close();
    resume();
}
window.gzArmory={
    get open(){return menu.open},
    close,
    show(onClose){
        if(!menu.isConnected) mount();
        if(menu.open) return;
        resume=onClose;
        el('equip-note').textContent='';
        const state=refresh();
        menu.showModal();
        el(state?'equip':'armory-back').focus({preventScroll:true});
        timer=setInterval(()=>{
            const next=refresh();
            if(!next) el('equip-note').textContent='';
            if(next===2 && el('equip-note').textContent) close();
        },300);
    }
};
})();
