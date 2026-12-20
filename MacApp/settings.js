(() => {
'use strict';
const lobby = window.LGWeb?.lobby ?? (location.pathname === '/Lobby.html');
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
sections.push(['damage','伤害','M3 19L9 12L13 16L21 5M14 5H21V12']);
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
const mapNotes=['保留地图原有的纹理和光影。','减少远处的纹理细节。','进一步柔化墙面和地面纹理。','Archetype · 用色块和明暗表现地图。','纹理为 0% 时仅显示白模。'];
// Original 10 × 12 arena numerals. Drawing the counters with even-odd paths
// keeps the same weight at small sizes on both standard and Retina panels.
const digits=[
    'M2 0H8L10 2V10L8 12H2L0 10V2ZM3 2L2.5 2.5V9.5L3 10H7L7.5 9.5V2.5L7 2Z',
    'M1 2L4 0H7V10H10V12H1V10H4.4V2.7L1 4Z',
    'M0 2L2 0H8L10 2V5L8.4 6.6L2.5 8.5V10H10V12H0V8L1.5 6.5L7.5 4.6V2.5L7 2H3L2.5 2.5V3.5H0Z',
    'M0 0H8L10 2V4.7L8.7 6L10 7.3V10L8 12H0V10H7L7.5 9.5V7.5L7 7H2.5V5H7L7.5 4.5V2.5L7 2H0Z',
    'M5.5 0H9V7H10V9H9V12H6.5V9H0V6.4ZM6.5 2.5L2.7 7H6.5Z',
    'M0 0H10L9 2H2.5V4.7H8L10 6.7V10L8 12H0V10H7L7.5 9.5V7.2L7 6.7H0Z',
    'M2.5 0H10L9 2H3.5L2.5 3V4.7H8L10 6.7V10L8 12H2L0 10V2.5ZM2.5 6.7V9.5L3 10H7L7.5 9.5V7.2L7 6.7Z',
    'M0 0H10V2L5 12H2.1L7.2 2.2H0Z',
    'M2 0H8L10 2V4.7L8.7 6L10 7.3V10L8 12H2L0 10V7.3L1.3 6L0 4.7V2ZM3 2L2.5 2.5V4.5L3 5H7L7.5 4.5V2.5L7 2ZM3 7L2.5 7.5V9.5L3 10H7L7.5 9.5V7.5L7 7Z',
    'M2 0H8L10 2V9.5L7.5 12H0L1 10H6.5L7.5 9V7.3H2L0 5.3V2ZM3 2L2.5 2.5V4.8L3 5.3H7.5V2.5L7 2Z'
];
function drawDamage(node,amount){
    drawArenaNumber(node,Math.max(1,Math.round(amount)));
}
function drawArenaNumber(node,amount){
    const value=String(amount);
    const width=value.length*11.5-1.5;
    node.style.width=width/12+'em';
    node.innerHTML='<svg viewBox="0 0 '+width+' 12" fill="currentColor" fill-rule="evenodd">'+
        Array.from(value,(d,i)=>'<path transform="translate('+i*11.5+' 0)" d="'+digits[d]+'"/>').join('')+'</svg>';
    node.dataset.amount=value;
}
const damageStyles={arena:'竞技场 · 散开上飘',float:'向上飘动',pop:'弹跳放大',plain:'静态淡出'};
const damageModes={
    low:{label:'精简 · 连击累计',limit:1,merge:450},
    normal:{label:'适中 · 短时合并',limit:4,merge:160},
    high:{label:'密集 · 逐次显示',limit:9,merge:0}
};
const damageDefaults={mistOn:true,mistSize:100,mistDensity:65,mistColor:'#d32636',mistSource:'builtin',damageOn:true,damageStyle:'arena',damageDensity:'high',damageGap:4,
    damageSize:10,damageTime:6,damageColor:'#ffffff',headColor:'#ffffff'};

// The preview and the in-game overlay share the same burst grouping and animation.
function damageLayer(root){
    let labels=[], lane=0;
    function clear(){
        for(const entry of labels) entry.animation.cancel();
        labels=[]; lane=0;
        root.replaceChildren();
    }
    function hit(amount,head,extend=false){
        if(!p.damageOn || !(amount>0) || !Number.isFinite(amount)) return;
        const now=performance.now(), mode=damageModes[p.damageDensity];
        let entry=labels.at(-1);
        if(extend && entry && now-entry.last<180){
            entry.total+=amount;entry.last=now;
            if(Number(entry.node.dataset.amount)!==Math.max(1,Math.round(entry.total)))drawDamage(entry.node,entry.total);
            return;
        }
        const streak=p.damageDensity==='low';
        if(entry && now-entry.last<p.damageTime*100 && now-(streak?entry.last:entry.start)<mode.merge){
            entry.animation.cancel();
        }else{
            if(labels.length>=mode.limit){
                const old=labels.shift();
                old.animation.cancel();
                old.node.remove();
            }
            if(!labels.length) lane=0;
            const node=document.createElement('span');
            node.className='gz-damage-number';
            root.append(node);
            entry={node,start:now,total:0,head:false,slot:lane++};
            labels.push(entry);
        }
        entry.total+=amount;
        entry.last=now;
        entry.head ||= head;
        const node=entry.node;
        drawDamage(node,entry.total);
        node.style.color=entry.head?p.headColor:p.damageColor;
        node.style.fontSize=p.damageSize+'px';
        const motion=matchMedia('(prefers-reduced-motion: reduce)').matches?'plain':p.damageStyle;
        let keys;
        if(motion==='arena'){
            // Each hit takes its own path relative to the live head position.
            // Alternate sides so the latest shot stays readable during a burst.
            const side=streak?0:entry.slot%2?1:-1;
            const x=side*(.88+Math.random()*.35);
            const drift=side*(.15+Math.random()*1.95);
            const rise=4.7+Math.random()*.45;
            const point=(t,opacity)=>({
                transform:'translate(calc(-50% + '+(x+drift*t)+'em),'+(-rise*t)+'em)',
                opacity,offset:t
            });
            keys=[point(0,1),point(.72,1),point(1,0)];
        }else{
            const cols=Math.sqrt(mode.limit), column=entry.slot%cols;
            const x=cols===1?0:cols===2?(column?1:-1)*1.66:[0,-2.62,2.62][column];
            node.style.left=x+'em';
            let row=0;
            for(let i=labels.length-1;i>=0;i--){
                const other=labels[i];
                if(other.slot%cols===column) other.node.style.bottom=(row++*1.23)+'em';
            }
            const lift=motion==='float'?1.1:0;
            const key=(y,scale,opacity,offset)=>({transform:'translate(-50%,'+y+'em) scale('+scale+')',opacity,offset});
            keys=[key(0,motion==='pop' ? .65 : 1,1,0),
                key(-lift*.13,motion==='pop'?1.26:1,1,.12),
                key(-lift*.32,1,1,.28),key(-lift*.72,1,1,.68),key(-lift,1,0,1)];
        }
        entry.animation=node.animate(keys,{duration:p.damageTime*100});
        entry.animation.onfinish=()=>{
            node.remove();
            labels=labels.filter(item=>item!==entry);
        };
    }
    return {hit,clear};
}
// The same mask renderer serves the preview and world hits. Only alpha is
// used from a local PNG. The preset's colour and density stay independent.
const impactPaint=(()=>{
    let mask=null, tint='', stamp=null, maskStatus='未找到自定义贴图';
    const make=()=>{const c=document.createElement('canvas');c.width=c.height=160;return c};
    function random(seed){
        return ()=>{seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed/4294967296};
    }
    function cloud(){
        const c=make(),ctx=c.getContext('2d'),rnd=random(627);
        for(let i=0;i<148;i++){
            const t=rnd()*Math.PI*2,d=Math.pow(rnd(),.64)*55;
            const r=(.24+rnd()*.76)*(72-d)*.55,x=80+d*Math.cos(t),y=80+d*Math.sin(t);
            const g=ctx.createRadialGradient(x,y,0,x,y,r);
            g.addColorStop(0,'rgba(255,255,255,.55)');
            g.addColorStop(.48,'rgba(255,255,255,.19)');
            g.addColorStop(1,'rgba(255,255,255,0)');
            ctx.fillStyle=g;ctx.fillRect(x-r,y-r,2*r,2*r);
        }
        return c;
    }
    const original=cloud();
    async function load(){
        if(!window.localMistMask)return;
        try{
            const img=new Image();
            img.src='data:image/png;base64,'+window.localMistMask;
            await img.decode();
            const c=make(),ctx=c.getContext('2d'),s=156/Math.max(img.width,img.height);
            ctx.drawImage(img,80-img.width*s/2,80-img.height*s/2,img.width*s,img.height*s);
            const data=ctx.getImageData(0,0,160,160).data;
            let peak=0;
            for(let i=3;i<data.length;i+=4)peak=Math.max(peak,data[i]);
            if(peak<8)throw Error('empty');
            mask=c;maskStatus='自定义 · mist.png';tint='';
        }catch{maskStatus='贴图不可用，使用内置血雾'}
        const option=byId('gz-mistSource').options[1];
        option.disabled=!mask;
        option.textContent=maskStatus;
        renderDamage();
    }
    function sprite(){
        const key=p.mistColor+p.mistSource;
        if(tint===key)return stamp;
        tint=key;
        stamp=make();
        const ctx=stamp.getContext('2d');
        ctx.drawImage(p.mistSource==='custom' && mask?mask:original,0,0);
        ctx.globalCompositeOperation='source-in';ctx.fillStyle=p.mistColor;
        ctx.fillRect(0,0,160,160);
        return stamp;
    }
    function mist(ctx,id,age,x,y,diameter){
        if(!p.mistOn || p.mistDensity===0 || age<0 || age>=360)return;
        const t=age/360, density=p.mistDensity/100, d=diameter*p.mistSize/100;
        const rnd=random(Math.imul(732437,id+41)),fade=(1-t)*(1-t),spread=1-Math.exp(-5*t);
        const angle=(rnd()-.5)*1.6;
        ctx.save();ctx.translate(x,y);
        const texture=sprite();
        for(let i=0;i<6;i++){
            const a=rnd()*6.283,r=(.12+rnd()*.29)*(.13+.87*spread),sz=d*(.42+.4*rnd())*(.45+spread);
            ctx.save();
            ctx.translate(d*(r*Math.cos(a)+angle*t*.2),d*(r*Math.sin(a)*.75-.19*t));
            ctx.rotate(a+t*angle);
            ctx.globalAlpha=Math.min(.84,.80*density*fade);
            ctx.drawImage(texture,-sz/2,-sz*.42,sz,sz*.84);ctx.restore();
        }
        ctx.fillStyle=p.mistColor;
        for(let i=0;i<Math.round(34*density);i++){
            const a=rnd()*6.283, v=.28+.64*rnd(), r=(.005+.010*rnd())*d;
            const xx=d*(.07+spread*v)*Math.cos(a),yy=d*((.07+spread*v)*Math.sin(a)*.68+.54*t*t);
            ctx.globalAlpha=Math.min(1,density*1.6)*(1-t);
            ctx.beginPath();ctx.ellipse(xx,yy,r*(2.5-spread),r*.64,a,0,Math.PI*2);ctx.fill();
        }
        ctx.restore();
    }
    function beam(ctx,age,x0,y0,x1,y1,h){
        const t=age/68;
        if(t>=1 || ![x0,y0,x1,y1].every(Number.isFinite))return;
        const dist=Math.hypot(x1-x0,y1-y0);
        if(dist<1)return;
        const tail=Math.max(0,(t-.15)/.85),tip=Math.min(1,.58+2.7*t);
        const x=x0+(x1-x0)*tail,y=y0+(y1-y0)*tail;
        const tx=x0+(x1-x0)*tip,ty=y0+(y1-y0)*tip;
        ctx.save();
        ctx.beginPath();ctx.moveTo(x,y);ctx.lineTo(tx,ty);
        const gradient=ctx.createLinearGradient(x,y,tx,ty);
        gradient.addColorStop(0,'rgba(255,214,129,.2)');
        gradient.addColorStop(.62,'#ffb14d');gradient.addColorStop(1,'#fffada');
        ctx.strokeStyle=gradient;
        const width=Math.max(1,h/580);
        ctx.lineWidth=width*3.1;ctx.globalAlpha=(1-t)*.24;ctx.stroke();
        ctx.lineWidth=width;ctx.globalAlpha=(1-t)*.97;ctx.stroke();ctx.restore();
    }
    function fit(c){
        const scale=Math.min(2,window.devicePixelRatio||1,1920/Math.max(1,c.clientWidth));
        const w=Math.max(1,Math.round(c.clientWidth*scale)),h=Math.max(1,Math.round(c.clientHeight*scale));
        if(c.width!==w || c.height!==h){c.width=w;c.height=h}
        return c.getContext('2d');
    }
    function mount(){
        const overlay=document.createElement('canvas');
        overlay.id='gz-shot-fx';overlay.setAttribute('aria-hidden','true');
        // A fixed screen-space tip prevents depth changes and camera movement
        // from pulling the beam away from the reticle. Feather the sides only.
        const ns='http://www.w3.org/2000/svg';
        const laser=document.createElementNS(ns,'svg'),cone=document.createElementNS(ns,'g');
        laser.id='gz-laser';laser.setAttribute('aria-hidden','true');
        laser.setAttribute('viewBox','0 0 1000 1000');
        laser.setAttribute('preserveAspectRatio','none');
        for(let i=1;i<=16;i++){
            const layer=document.createElementNS(ns,'path'),r=i/16;
            layer.setAttribute('d',`M${-r*.07} 0H${r*.07}L${r} 1H${-r}Z`);
            layer.setAttribute('fill',i<7?'#abdfff':'#509fff');
            layer.setAttribute('fill-opacity',String(.04*(1-r*r)));
            cone.append(layer);
        }
        laser.append(cone);
        const box=byId('canvas-container');
        box.append(overlay,laser);
        let drawn=false,primed=false,sampled=false,previous='';
        function extinguish(){
            drawn=false;
            if(laser.style.display!=='none')laser.style.display='none';
        }
        function showBeam(){
            if(!ready || modal.open || !document.pointerLockElement)return;
            laser.style.display='block';
            drawn=true;
        }
        extinguish();
        window.practiceBeam=(mx,my,active,canStart)=>{
            sampled=true;primed=!!canStart;
            if(!active && !primed)return;
            const centered=p.centerShot;
            const dx=centered?0:(mx-.5)*1000,dy=(my-.5)*1000;
            const aspect=box.clientWidth/Math.max(1,box.clientHeight);
            const length=Math.hypot(dx*aspect,dy);
            if(!length || !aspect)return;
            const radius=centered && (!p.firstPerson || !p.centerGun)?290:Math.max(19,length*.175);
            const a=radius*dy/(aspect*length),b=-radius*dx*aspect/length;
            const transform=`matrix(${a} ${b} ${dx} ${dy} 500 500)`;
            if(transform!==previous){cone.setAttribute('transform',transform);previous=transform}
            if(active)showBeam();
        };
        // Present the current muzzle immediately, before the next simulation tick.
        addEventListener('mousedown',e=>{
            if(primed && e.target===byId('canvas') && p.keys.UseWeapon==='Mouse'+e.button)showBeam();
        },true);
        addEventListener('keydown',e=>{if(primed && !e.repeat && p.keys.UseWeapon===e.code)showBeam()},true);
        addEventListener('mouseup',e=>{if(p.keys.UseWeapon==='Mouse'+e.button)extinguish()},true);
        addEventListener('keyup',e=>{if(p.keys.UseWeapon===e.code)extinguish()},true);
        addEventListener('blur',extinguish);
        document.addEventListener('pointerlockchange',()=>{if(!document.pointerLockElement)extinguish()});
        let pending=[],active=false;
        window.practiceFX=(...shot)=>{
            if(ready && !modal.open && pending.length<32 && (shot[6] || (p.mistOn && shot[5])))pending.push(shot);
        };
        return ()=>{
            if(!sampled || modal.open)primed=false;
            sampled=false;
            if(!drawn || modal.open)extinguish();
            drawn=false;
            if(!pending.length && !active)return;
            const ctx=fit(overlay),w=overlay.width,h=overlay.height;
            ctx.clearRect(0,0,w,h);
            active=pending.length>0;
            if(!modal.open){
                // Group near-simultaneous pellet hits to keep the target legible.
                let count=0,lastX=-2,lastY=-2,lastAge=-100;
                for(const [id,age,x,y,span,blood,trace,mx,my] of pending){
                    if(blood && count<8 && !(Math.abs(age-lastAge)<10 && Math.hypot(x-lastX,y-lastY)<.06)){
                        mist(ctx,id,age,w*x,h*y,h*Math.min(.31,span));
                        lastX=x;lastY=y;lastAge=age;count++;
                    }
                    if(trace)beam(ctx,age,mx*w,my*h,x*w,y*h,h);
                }
            }
            pending.length=0;
        };
    }
    return {load,mount,mist,fit,hasMask:()=>!!mask};
})();
let drawImpacts=()=>{},mistPage=false,mistFrame=0;
function previewMist(){
    const c=byId('gz-mist-preview');
    const start=performance.now();
    function draw(now){
        const ctx=impactPaint.fit(c),w=c.width,h=c.height;
        ctx.clearRect(0,0,w,h);
        if(!p.mistOn)return;
        let elapsed=now-start;
        if(matchMedia('(prefers-reduced-motion: reduce)').matches)elapsed=65;
        const phase=elapsed%1050,n=Math.floor(elapsed/1050)*3;
        for(let i=0;i<3;i++)impactPaint.mist(ctx,n+i,phase-141*i,w*(.5+[0,.017,-.011][i]),h*(.53+[0,-.08,.05][i]),h*.6);
        if(!matchMedia('(prefers-reduced-motion: reduce)').matches)mistFrame=requestAnimationFrame(draw);
    }
    draw(start);
}

let damageHUD, damageDemo, demoTimer;
function mountDamageHUD(){
    const anchor=byId('gz-damage-anchor');
    damageHUD=damageLayer(anchor);
    // The engine invokes localFrame after drawing the world. Read the projection
    // of that very frame, including camera rotation, zoom and target movement.
    let visible=false;
    window.practiceAnchor=(x,y)=>{
        const pad=p.damageSize*(p.damageDensity==='low'?2:4);
        anchor.style.left='clamp('+pad+'px,'+(x*100)+'%,calc(100% - '+pad+'px))';
        anchor.style.top='max('+(p.damageSize+1)+'px,calc('+(y*100)+'% - '+p.damageGap+'px))';
        visible=true;
    };
    damageHUD.track=()=>{
        if(!anchor.childElementCount) return;
        visible=false;
        Module._PracticeDamageAnchor();
        anchor.hidden=!visible;
    };
    window.practiceDamage=(amount,head,extend)=>{
        if(ready && !modal.open && p.damageOn) damageHUD.hit(amount,!!head,!!extend);
    };
}
function stopDamageDemo(){
    cancelAnimationFrame(mistFrame);
    clearTimeout(demoTimer);
    damageDemo?.clear();
}
function renderDamage(){
    stopDamageDemo();
    if(current!=='damage' || !modal.open) return;
    byId('gz-mist-panel').hidden=!mistPage;
    byId('gz-number-panel').hidden=mistPage;
    for(const b of modal.querySelectorAll('[data-impact]'))b.setAttribute('aria-pressed',String((b.dataset.impact==='mist')===mistPage));
    if(mistPage){
        for(const input of byId('gz-mist-panel').querySelectorAll('[data-setting]'))
            input.disabled=!p.mistOn && input.id!=='gz-mistOn';
        byId('gz-mist-status').textContent=!p.mistOn?'血雾已关闭':p.mistSource==='custom'&&!impactPaint.hasMask()?'贴图未加载 · 使用内置血雾':'命中预览';
        previewMist();return;
    }
    for(const input of byId('gz-number-panel').querySelectorAll('[data-setting]'))
        input.disabled=!p.damageOn && input.id!=='gz-damageOn';
    const sample=byId('gz-damage-sample');
    const space=byId('gz-damage-status').parentElement.clientHeight-21;
    const extent=p.damageGap+p.damageSize*(p.damageStyle==='arena'?6.2:4.7);
    const scale=Math.min(1,Math.max(1,space)/extent);
    sample.style.bottom=(p.damageGap*scale)+'px';
    sample.style.transform='scale('+scale+')';
    byId('gz-damage-status').textContent=p.damageOn?'连射预览':'已关闭';
    if(!p.damageOn) return;
    damageDemo ??= damageLayer(byId('gz-damage-sample'));
    let i=0;
    function burst(){
        damageDemo.hit(19,i===4);
        i=(i+1)%7;
        demoTimer=setTimeout(burst,i?92:p.damageTime*100+360);
    }
    burst();
}

const defaults = {...damageDefaults,showHitbox:false,mapQuality:0,whiteShade:true,whiteTexture:0,whiteColor:false,healthOnly:false,firstPerson:false,centerShot:false,centerGun:false,fov:70,gunX:0,gunY:0,gunZ:0,gunRoll:0,hideHands:false,frameRate:window.localSettings?.rateAvailable===false?60:120,resolution:'auto',scale:125,fps:false,sensitivity:100,invert:false,music:30,effects:30,
    theme:'#e4e4e4',panelTransparency:15,shape:'original',color:colors[0],size:24,keys:Object.fromEntries(bindings.map(([id,,key])=>[id,key]))};
function validate(s){
    const prefs=structuredClone(defaults);
    for(const k of ['fps','invert','firstPerson','centerShot','centerGun','healthOnly','whiteShade','whiteColor','hideHands','damageOn','mistOn','showHitbox']) if(typeof s[k]==='boolean') prefs[k]=s[k];
    for(const [k,min,max] of [['panelTransparency',0,100],['mapQuality',0,mapLevels.length-1],['fov',60,110],['whiteTexture',0,100],['scale',50,200],['sensitivity',5,300],['music',0,100],['effects',0,100],['size',6,64],['damageGap',0,96],['damageSize',7,36],['damageTime',4,20],['mistSize',25,250],['mistDensity',0,100]])
        if(Number.isInteger(s[k]) && s[k]>=min && s[k]<=max) prefs[k]=s[k];
    for(const key of ['gunX','gunY','gunZ','gunRoll'])
        if(validGrip(key,s[key]))prefs[key]=s[key];
    if(Object.hasOwn(damageStyles,s.damageStyle)) prefs.damageStyle=s.damageStyle;
    if(Object.hasOwn(damageModes,s.damageDensity)) prefs.damageDensity=s.damageDensity;
    if(s.mistSource==='custom')prefs.mistSource='custom';
    for(const k of ['damageColor','headColor','mistColor'])
        if(typeof s[k]==='string' && /^#[a-f0-9]{6}$/i.test(s[k])) prefs[k]=s[k];
    // Apply the new preset once to legacy profiles. Keep custom colours,
    // visibility, lifetime, key bindings and all unrelated settings.
    if(!Object.hasOwn(s,'damageGap')){
        for(const k of ['damageDensity','damageStyle','damageSize']) prefs[k]=defaults[k];
        if(prefs.headColor.toLowerCase()==='#ffb53d') prefs.headColor=defaults.headColor;
    }
    if(s.frameRate===60) prefs.frameRate=60;
    if(sizes.includes(s.resolution)) prefs.resolution=s.resolution;
    if(Object.hasOwn(styles,s.shape)) prefs.shape=s.shape;
    if(/^#[a-f0-9]{6}$/i.test(s.color)) prefs.color=s.color;
    if(typeof s.theme==='string' && /^#[a-f0-9]{6}$/i.test(s.theme)) prefs.theme=s.theme.toLowerCase();
    const keys=Object.keys(prefs.keys).map(id=>s.keys?.[id]);
    if(keys.every(allowed) && new Set(keys).size===keys.length) prefs.keys=Object.fromEntries(bindings.map(([id],i)=>[id,keys[i]]));
    prefs.lgBest=Number.isInteger(s.lgBest) && s.lgBest>0 && s.lgBest<=6000 ? s.lgBest : 0;
    return prefs;
}
const p=window.gunzPrefs=validate(window.localSettings||{});
let practice,challenge;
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
    Module._WasmHealthOnly(+p.healthOnly);
    const health=byId('gz-health');
    health.hidden=true;
    let hasHealth=false;
    window.localHealth=(hp,max)=>{
        if(!p.healthOnly || max<=0)return;
        hasHealth=true;
        const value=Math.max(0,Math.round(hp));
        if(health.dataset.amount===String(value))return;
        drawArenaNumber(health,value);
        health.setAttribute('aria-label','血量 '+value);
    };
    if(p.fps){count=0;last=performance.now()}
    window.localFrame=()=>{
        const hideHealth=!hasHealth;
        if(health.hidden!==hideHealth) health.hidden=hideHealth;
        hasHealth=false;
        if(p.fps) frame();
        drawImpacts();
        damageHUD.track();
    };
}
function applyEngine(rebind){
    if(!ready) return;
    const n=Module._WasmLocalOptions(p.sensitivity,+p.invert,p.music,p.effects,+rebind);
    if(rebind && n!==bindings.length) console.warn('Unexpected binding count',n);
    return n;
}
function applyMapQuality(){
    if(ready) Module._WasmMapQuality(p.mapQuality,+p.whiteShade,p.whiteTexture,+p.whiteColor);
}
function applyView(){
    if(ready) Module._WasmLocalView(+p.firstPerson,p.fov,p.gunX,p.gunY,+p.hideHands,p.gunRoll,p.centerShot?(p.centerGun?2:1):0,p.gunZ);
}
function chooseView(firstPerson){
    if(p.firstPerson===firstPerson)return;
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
    applyHitbox();
    applyEngine(true);
    syncHUD();
    updateSize();
    if(Module._PracticeGet(4)>=0 && Module._LGStart){
        byId('gz-lg').hidden=false;
        if(new URLSearchParams(location.search).get('lg')==='1') challenge.prepare();
    }
};
function applyHitbox(){
    if(ready) Module._WasmShowHitbox(+p.showHitbox);
}
function save(type){
    if(type==='appearance'||type==='all') applyHitbox();
    if(['quality','video','all'].includes(type)) applyMapQuality();
    if(type==='view'||type==='all') applyView();
    if(type==='video'||type==='all'){
        if(!lobby) window.dispatchEvent(new Event('resize'));
        updateSize();
    }
    if(['keys','mouse','audio','all'].includes(type)) applyEngine(type==='keys'||type==='all');
    if(['video','status','aim','all'].includes(type)) syncHUD();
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
    if(document.activeElement?.matches('#gz-hex,[data-grip]')) document.activeElement.blur();
    releaseBinding();
    modal.classList.remove('gz-adjusting');
    if(current==='console' && !lobby) practice.leave();
    stopDamageDemo();
    modal.close();
    resumeGame();
}
function pauseInputs(wasCaptured=false){
    damageHUD?.clear();
    recapture=wasCaptured||!!document.pointerLockElement;
    window.clearGameInputs?.();
    if(document.pointerLockElement) send('release');
    window.optionsOpen=true;
}
window.toggleOptions=(wasCaptured=false)=>{
    if(challenge?.panel.open)return;
    if(!modal) return;
    if(binding){releaseBinding();byId('gz-note').textContent='已取消改键。';return}
    if(modal.open){close();return}
    if(lobby && byId('dialog').open) byId('dialog').close();
    pauseInputs(wasCaptured);
    switchSection(current);
    modal.showModal();
    if(current==='damage') renderDamage();
    if(current==='console' && !lobby) practice.show();
    else byId('gz-done').focus({preventScroll:true});
};
window.togglePractice=(wasCaptured=false)=>{
    if(challenge?.panel.open || challenge?.active){window.toggleOptions(wasCaptured);return}
    if(!modal)return;
    if(modal.open && current==='console'){close();return}
    if(modal.open){switchSection('console');return}
    current='console';
    window.toggleOptions(wasCaptured);
};
addEventListener('keydown',e=>{
    if(!modal) return;
    if(challenge?.panel.open){
        e.stopImmediatePropagation();
        if(e.key==='Escape'){e.preventDefault();send('lobby')}
        return;
    }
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
    if(e.target.matches?.('#gz-hex,[data-grip]') && e.key==='Enter' && !e.isComposing){e.preventDefault();e.target.blur()}
    e.stopImmediatePropagation();
    if(binding){
        e.preventDefault();
        if(!e.repeat && !e.metaKey) bind(e.code);
    }
},true);
addEventListener('keyup',e=>{if(challenge?.panel.open || modal?.open)e.stopImmediatePropagation()},true);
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
// The range is a convenient drag span, independent of the stored value.
function validGrip(key,n){
    return Number.isFinite(n) && (key==='gunRoll' || Number.isFinite(Math.fround(n)));
}
function gripSlider(key,label,span,unit){
    return `<div class="gz-row gz-offset">
        <label for="gz-${key}">${label}</label>
        <input id="gz-${key}" type="range" min="-${span}" max="${span}" data-span="${span}" data-setting="${key}">
        <label class="gz-numeric"><input type="text" inputmode="decimal" autocomplete="off" spellcheck="false"
            id="gz-value-${key}" data-grip="${key}" aria-label="${label}数值" aria-describedby="gz-view-note"><b>${unit}</b></label>
    </div>`;
}
function bindGrip(input){
    const key=input.dataset.grip;
    let before;
    input.onfocus=()=>{before=p[key];input.select()};
    input.oninput=()=>{
        const text=input.value.trim().replace('−','-').replace(',','.');
        const value=Number(text);
        const ok=/^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?$/.test(text) && validGrip(key,value);
        input.setAttribute('aria-invalid',String(!ok));
        if(ok){p[key]=value;render();applyView()}
    };
    input.onblur=()=>{
        if(input.getAttribute('aria-invalid')==='true')p[key]=before;
        input.removeAttribute('aria-invalid');
        input.value=String(p[key]);
        render();
        if(p[key]!==before)save('view');
        else applyView();
    };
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
    style.setProperty('--gz-primary',c);
    // Fade only the backdrop of each panel, keeping its controls legible.
    style.setProperty('--gz-panel-alpha',String((100-p.panelTransparency)/100));
    for(const chip of document.querySelectorAll('[data-theme]'))
        chip.setAttribute('aria-pressed',String(chip.dataset.theme===c));
    if(byId('gz-hex')) byId('gz-hex').value=c.toUpperCase();
}
window.customWallpaper=!!window.localSettings?.wallpaper;
let importing=false;
function refreshPhoto(){
    const custom=window.customWallpaper;
    const url=window.LGWeb ? window.LGWeb.photo(custom) : (custom?'/wallpaper.jpg?v='+Date.now():'/background.jpg');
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
 const modes=['original','nacl','short','long','random','reactive','advanced','stop','hybrid'];
 const labels=['原版游走','Nacl 压迫','连续短步','连续长步','随机变向','反应变向','进阶跳跃','停顿变向','综合模式'];
 const spreadStatus=()=>get(25)?'激光无散布，关闭激光后散布将'+(get(24)?'开启。':'保持关闭。'):
    get(24)?'子弹散布已开启':'子弹散布已关闭';
 const aimModes=['off','body','head'];
 const aimStatus=()=>['锁定已关闭','自动锁身','自动锁头'][get(23)];
 const chooser=byId('gz-mode');
 modes.forEach((v,i)=>chooser.add(new Option(labels[i],v)));
 chooser.onchange=()=>submit('bot mode '+chooser.value);
 const coords=document.createElement('div');
 coords.id='gz-coords';
 coords.hidden=true;
 byId('canvas-container').append(coords);
 let timer=0;
 function position(){
    return ['X','Y','Z'].map((axis,i)=>axis+' '+get(13+i).toFixed(1)).join('  ');
 }
 function drawPosition(){
    if(!available()){coords.hidden=true;return}
    const text=position();
    if(coords.textContent!==text)coords.textContent=text;
    coords.hidden=false;
 }
 function showPosition(on){
    clearInterval(timer);timer=0;coords.hidden=!on;
    if(on){drawPosition();timer=setInterval(drawPosition,50)}
 }
 byId('gz-coord-switch').onclick=()=>submit('coords '+(timer?'off':'on'));
 const fmt=k=>Number(get(k).toFixed(3))+'×';
 const history=[];
 const input=byId('gz-command'),output=byId('gz-log'),stats=byId('gz-stats');
 let cursor=0,draft='',initialized=false;
 function available(){
    return ready && typeof Module!=='undefined' && typeof Module._PracticeGet==='function' && get(1)>0;
 }
 function update(){
    let info='玩家   '+fmt(1)+' 大小   /   '+fmt(2)+' 地速      ·      弹药 '+(get(3)?'无限':'有限');
    if(get(25))info+='   /   蓝色激光';
    else if(!get(24))info+='   /   无散布';
    if(get(4)>=0) info+='\nBot    '+(get(4)?(get(8)?'佐助':'默认模型')+'   /   '+fmt(5)+' 大小   /   '+(get(6)?fmt(6)+' 地速':'已暂停'):'已关闭')+'      ·      命中 '+get(7);
    info=info.replace('弹药 ', '坐标 '+(timer?'开':'关')+'   /   弹药 ');
    if(get(23)>0)info+='   /   '+aimStatus();
    stats.textContent=info;
    byId('gz-coord-switch').textContent=timer?'隐藏坐标':'显示坐标';
    chooser.hidden=get(4)<0;
    chooser.value=modes[get(9)]||'original';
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
    log('lighting gun   按住攻击持续发射蓝色激光     lighting gun off   关闭');
    log('spread off   关闭子弹散布     spread on   恢复散布     spread   查询');
    log('ammo on / off   无限子弹     reset   重置     status   状态');
    log('coords on / off   显示或隐藏玩家坐标     coords   查看当前位置');
    if(get(4)>=0){
        log('aim body   自动锁身     aim head   自动锁头     aim off   关闭     aim   查看状态');
        log('bot size 0.8    大小 0.5–2      bot speed 0    地速 0–3，0 暂停');
        log('bot here   召回     bot off / on   隐藏或显示');
        log('bot mode nacl   压迫走位     bot mode original   原版游走');
        log('bot mode hybrid   综合轮换     short / long / random / reactive / advanced / stop');
        log('bot reaction 180   延迟 80–600 ms     bot distance 12   距离 6–14 m');
        log('bot randomness 85   随机度 0–100     bot mode   当前步法');
    }
 }
 function set(k,v){
    const r=Module._PracticeSet(k,v);
    if(r===-1)throw Error('仅 Thunderstruck 提供 Bot。');
    if(r===-2)throw Error('附近没有空位，请到开阔处再用 bot here。');
    if(r===-3)throw Error('Bot 已隐藏，请先输入 bot on。');
    if(r!==1)throw Error('请等待地图加载完成。');
 }
 function modeStatus(){
    return labels[get(9)]+(get(9)===8?' · '+labels[get(22)]:'')+' ('+modes[get(9)]+')   反应 '+get(10)+' ms   距离 '+Number(get(11).toFixed(2))+' m   随机度 '+Number(get(12).toFixed(2));
 }
 function run(raw){
    const cmd=raw.trim().toLowerCase().replace(/^\//,'').replace(/\s+/g,' ');
    if(cmd==='clear'){ output.replaceChildren();return }
    if(cmd==='help'){help();return}
    if(cmd==='status'){
        update();log(stats.textContent);log(spreadStatus());
        if(get(4)>=0)log(modeStatus()+'   /   '+aimStatus());
        if(timer)log(position());
        return;
    }
    if(cmd==='reset'){
        set(1,1);set(2,1);set(3,0);set(25,0);set(24,1);
        showPosition(false);lastPace=1;
        if(get(4)>=0){set(23,0);set(5,1);set(6,1);set(9,0);set(10,180);set(11,12);set(12,85);set(4,1)}
        log('练习参数已重置，已关闭激光、恢复散布并隐藏坐标。'+(get(4)>=0?'已恢复原版游走并关闭锁定。':''));return;
    }
    const parts=cmd.split(' ');
    const bot=parts[0]==='bot';
    if(bot)parts.shift();
    const [key,arg]=parts;
    if(!bot && key==='lighting'){
        if(arg!=='gun' || parts.length>3 || (parts.length===3 && !['on','off'].includes(parts[2])))
            throw Error('请输入 lighting gun 或 lighting gun off。');
        set(25,+(parts[2]!=='off'));
        log(get(25)?'蓝色激光已开启。按住攻击持续发射，松开即停。':'蓝色激光已关闭。'+spreadStatus());
        return;
    }
    if(!bot && key==='spread'){
        if(parts.length===1){log(spreadStatus());return}
        if(parts.length!==2 || !['on','off','1','0'].includes(arg))throw Error('请输入 spread off 或 spread on。');
        set(24,+(arg==='on'||arg==='1'));log(spreadStatus());return;
    }
    if(!bot && (key==='aim' || key==='lock')){
        if(get(4)<0)throw Error('仅 Thunderstruck 提供 Bot。');
        if(parts.length===1){log(aimStatus());return}
        const mode=aimModes.indexOf(arg);
        if(parts.length!==2 || mode<0)throw Error('请输入 aim body、aim head 或 aim off。');
        set(23,mode);log(aimStatus());return;
    }
    if(!bot && ['coords','coord','pos','showpos'].includes(key)){
        if(parts.length===1){log(position());return}
        if(parts.length!==2 || !['on','off','1','0','toggle'].includes(arg))throw Error('请输入 coords on 或 coords off。');
        showPosition(arg==='toggle'?!timer:arg==='on'||arg==='1');
        log(timer?'玩家坐标已显示   '+position():'玩家坐标已隐藏。');return;
    }
    if(bot && get(4)<0)throw Error('仅 Thunderstruck 提供 Bot。');
    if(bot && key==='mode'){
        if(parts.length===1){log(modeStatus());return}
        const mode=modes.indexOf(['all','mix','mixed','综合'].includes(arg)?'hybrid':arg);
        if(parts.length!==2 || mode<0)throw Error('可选模式   '+modes.join(' / '));
        set(9,mode);log(modeStatus()+(get(4)?get(6)?'':'   已暂停':'   已隐藏'));return;
    }
    if(bot && ['reaction','distance','randomness'].includes(key)){
        const [id,min,max]={reaction:[10,80,600],distance:[11,6,14],randomness:[12,0,100]}[key];
        const value=Number(arg);
        if(parts.length!==2 || !/^(?:\d+\.?\d*|\.\d+)$/.test(arg) || value<min || value>max || (id===10 && !Number.isInteger(value)))
            throw Error('bot '+key+' 需要 '+min+' 到 '+max+' 之间的'+(id===10?'整数。':'数字。'));
        set(id,value);log(modeStatus()+(get(9)===0?'   原版游走不使用这些参数。':''));return;
    }
    if(bot && ['on','off','here'].includes(key) && parts.length===1){
        set(4,+(key!=='off'));log(key==='off'?'Bot 已隐藏，锁定已关闭。':'Bot 已召回。');return;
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
    chooser.disabled=!ok;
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

// Time and contact come from simulation ticks, never from damage popups.
function createLGChallenge(){
    const read=n=>Module._PracticeGet(n);
    const hud=document.createElement('div');
    hud.id='lg-hud';hud.hidden=true;
    hud.innerHTML='<div><b>LG</b><time></time><span>得分 <strong>0</strong></span><span>命中率 <strong>—</strong></span></div><i></i>';
    const count=document.createElement('div');
    count.id='lg-count';count.hidden=true;
    const panel=document.createElement('dialog');
    panel.id='lg-panel';
    panel.innerHTML=`
        <div class="lg-tag"><svg viewBox="0 0 24 24"><path d="M14 2 4 14h7l-1 8 10-13h-7z"/></svg> THUNDERSTRUCK <span>60 秒</span></div>
        <h2>LG 挑战</h2>
        <p></p><div class="lg-record"></div>
        <div class="lg-buttons"><button id="lg-back">返回大厅</button><button id="lg-go">开始挑战</button></div>`;
    document.body.append(hud,count,panel);
    const time=hud.querySelector('time'), bar=hud.querySelector('i');
    const [score,acc]=hud.querySelectorAll('strong');
    const title=panel.querySelector('h2'), info=panel.querySelector('p'), record=panel.querySelector('.lg-record');
    const go=byId('lg-go'), start=byId('gz-lg');
    let active=false, frame=0;
    const points=ms=>Math.min(6000,Math.round(ms/10));
    const rate=(hit,fired)=>fired>0?(hit*100/fired).toFixed(1)+'%':'—';
    const fmt=n=>n.toLocaleString('en-US');
    function present(){
        hud.hidden=count.hidden=true;
        if(modal.open){recapture=false;close()}
        pauseInputs();
        send('release');
        panel.showModal();
        go.focus({preventScroll:true});
    }
    function prepare(){
        if(!ready || !Module._LGStart(0))return;
        if(current==='console')switchSection('video');
        modal.querySelector('[data-tab=console]').hidden=true;
        start.textContent='重新挑战';
        active=true;
        title.textContent='LG 挑战';
        info.innerHTML='按住攻击键，让激光持续照中移动目标。<br>每命中 1 秒得 100 分，满分 6,000 分。';
        record.textContent='无限弹药　·　手动瞄准　·　个人最佳 '+fmt(p.lgBest);
        go.textContent='开始挑战';
        present();
    }
    function tick(){
        const phase=read(30), ms=read(31), hit=read(32), fired=read(33);
        const value=points(hit), accuracy=rate(hit,fired);
        if(phase===4){
            const best=value>p.lgBest;
            if(best){p.lgBest=value;save('lg')}
            title.innerHTML=fmt(value)+' <small>分</small>';
            info.innerHTML='<span>命中时长 <b>'+(hit/1000).toFixed(2)+' 秒</b></span><span>命中率 <b>'+accuracy+'</b></span>';
            record.textContent=(best?'新纪录　·　':'')+'个人最佳 '+fmt(p.lgBest)+' 分';
            go.textContent='再来一次';
            present();
            return;
        }
        if(phase!==2 && phase!==3)return;
        const waiting=phase===2;
        count.hidden=!waiting;
        if(waiting)count.textContent=Math.max(1,Math.ceil(ms/1000));
        const remain=waiting?60000:ms, seconds=Math.ceil(remain/1000);
        const clock=seconds===60?'1:00':'0:'+String(seconds).padStart(2,'0');
        if(time.textContent!==clock)time.textContent=clock;
        if(score.textContent!==String(value))score.textContent=String(value);
        if(acc.textContent!==accuracy)acc.textContent=accuracy;
        bar.style.transform='scaleX('+(remain/60000)+')';
        hud.classList.toggle('lg-last',remain<=10000);
        frame=requestAnimationFrame(tick);
    }
    go.onclick=()=>{
        if(!Module._LGStart(1))return;
        panel.close();
        window.optionsOpen=false;
        byId('canvas').focus({preventScroll:true});
        send('capture');
        hud.hidden=false;
        cancelAnimationFrame(frame);
        tick();
    };
    start.onclick=()=>{
        cancelAnimationFrame(frame);
        recapture=false;
        close();
        prepare();
    };
    byId('lg-back').onclick=()=>send('lobby');
    panel.oncancel=e=>{e.preventDefault();send('lobby')};
    return {panel,prepare,get active(){return active}};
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
          <p>进图后可调整大小、地速、弹药并显示坐标。<br>在 Thunderstruck 还可以切换 Bot 步法。</p>
          <button id="gz-start-console">进入地图并打开控制台</button>
      </div>`:`
      <div id="gz-stats"></div>
      <div class="gz-tools">
        <button id="gz-ammo">开启无限子弹</button><button id="gz-here">召回 Bot</button>
        <button id="gz-pause">暂停 Bot</button><button id="gz-bot">隐藏 Bot</button>
        <select id="gz-mode" aria-label="Bot 移动模式" hidden></select>
        <button id="gz-coord-switch">显示坐标</button>
        <button id="gz-help">指令帮助</button>
      </div>
      <div role="log" id="gz-log" aria-label="指令记录"></div>
      <div class="gz-prompt">
        <input id="gz-command" aria-label="练习指令" placeholder="输入指令，按回车执行" maxlength="80" autocomplete="off" autocapitalize="off" spellcheck="false">
        <button id="gz-run">执行 ↵</button>
      </div>`}
    </div>
    <div data-page="appearance">
        <label class="gz-row gz-hitbox"><span>显示受击模型<small>半透明胶囊体标出命中范围，隐藏后判定不变</small></span><input type="checkbox" class="gz-switch" id="gz-showHitbox" data-setting="showHitbox"></label>
        <div class="gz-wall">
            <img id="gz-photo" alt="大厅背景预览">
            <div>
                <b>大厅背景图</b>
                <div id="gz-photo-state" role="status"></div>
                <div class="gz-pick"><button id="gz-photo-pick">选择图片…</button><button id="gz-photo-default">恢复默认图</button></div>
                <small>JPG、PNG、HEIC 或 WebP，最大 64 MB</small>
            </div>
        </div>
        ${slider('panelTransparency','面板透明度',0,100)}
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
            <label id="gz-color-row" hidden>彩色纹理<input type="checkbox" class="gz-switch" id="gz-whiteColor" data-setting="whiteColor"></label>
            <label id="gz-shade-row" hidden>白模明暗<input type="checkbox" class="gz-switch" id="gz-whiteShade" data-setting="whiteShade"></label>
        </div>
        ${slider('whiteTexture','白模纹理强度',0,100)}
        <div class="gz-row"><span>角色状态显示</span>
            <div class="gz-rates gz-status" role="group" aria-label="角色状态显示">
                <button data-status="full">左上角完整显示</button><button data-status="hp">底部仅显示血量</button>
            </div>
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
        ${toggle('centerShot','居中射击')}
        ${slider('fov','视野角度 (FOV)',60,110)}
        <div id="gz-center-options" hidden>
            ${toggle('centerGun','显示居中枪械')}
            <div class="gz-center-note">枪口与准星在同一条中线上。关闭枪械显示时，光束从画面底部中央射出。</div>
        </div>
        <div class="gz-grip">
            <div class="gz-grip-head">
                <b>第一人称持枪位置</b>
                <label class="gz-gun-only">只显示枪械<input type="checkbox" class="gz-switch" id="gz-hideHands" data-setting="hideHands"></label>
                <button id="gz-grip-reset">重置位置和角度</button>
            </div>
            ${gripSlider('gunX','水平位置',20,'%')}
            ${gripSlider('gunY','垂直位置',15,'%')}
            ${gripSlider('gunZ','前后距离',20,'cm')}
            ${gripSlider('gunRoll','枪械倾斜角度',90,'°')}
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
    <div data-page="damage" hidden>
        <div class="gz-impact-tabs" role="group" aria-label="伤害效果">
            <button data-impact="numbers" aria-pressed="true">伤害数字</button>
            <button data-impact="mist" aria-pressed="false">命中血雾</button>
        </div>
        <div id="gz-number-panel">
        <div class="gz-damage-demo" aria-hidden="true">
            <small id="gz-damage-status"></small>
            <div class="gz-damage-runner">
                <div id="gz-damage-sample"></div>
                <svg width="26" height="22" viewBox="0 0 26 22" fill="currentColor">
                    <path d="M9 2L11 0H15L17 2V8L15 10H11L9 8ZM1 22V16L4 13L9 11L13 14L17 11L22 13L25 16V22Z"/>
                </svg>
            </div>
        </div>
        <div class="gz-damage-config">
            ${toggle('damageOn','显示伤害数字')}
            <label>普通命中<input type="color" id="gz-damageColor" data-setting="damageColor"></label>
            <label>爆头命中<input type="color" id="gz-headColor" data-setting="headColor"></label>
        </div>
        ${select('damageStyle','显示样式',damageStyles)}
        ${select('damageDensity','密集程度',Object.fromEntries(Object.entries(damageModes).map(([k,v])=>[k,v.label])))}
        ${slider('damageGap','距目标头顶',0,96)}
        ${slider('damageSize','数字大小',7,36)}
        ${slider('damageTime','显示时长',4,20)}
        </div>
        <div id="gz-mist-panel" hidden>
            <div id="gz-mist-demo" aria-hidden="true">
                <small id="gz-mist-status"></small>
                <svg viewBox="0 0 84 100" fill="none">
                   <path d="M32 29V19L35 11L43 8L51 11L54 19V29L49 35V39L67 45L73 54L78 78L68 80L60 60L59 92H25L24 60L16 80L6 78L11 54L17 45L36 39V35Z" fill="currentColor" fill-opacity=".72"/>
                   <path d="M42 0V100M0 54H84" stroke="#fff" stroke-dasharray="2 4" opacity=".32"/>
                   <circle cx="42" cy="54" r="36" stroke="#fff" opacity=".26"/>
                </svg>
                <canvas id="gz-mist-preview"></canvas>
            </div>
            <div class="gz-damage-config">${toggle('mistOn','显示命中血雾')}<label class="gz-row"><span>血雾颜色</span><input type="color" id="gz-mistColor" data-setting="mistColor"></label></div>
            ${slider('mistSize','血雾大小',25,250,5)}
            ${slider('mistDensity','血雾浓度',0,100)}
            ${select('mistSource','雾形贴图',{builtin:'内置 · 扩散',custom:'自定义 · 未加载'})}
            <p class="gz-mist-note">将透明 PNG 放入 <code>Effects/BloodMist/mist.png</code>，重进地图后选择。<br>最大 2048 × 2048、2 MB。贴图控制雾形，颜色由上方设置。</p>
        </div>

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
    ${lobby?'':'<button id="gz-lg" hidden>LG 挑战</button><button id="gz-lobby">返回大厅</button>'}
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
        challenge=createLGChallenge();
        byId('canvas-container').insertAdjacentHTML('beforeend','<div id="gz-damage-layer" aria-hidden="true"><div id="gz-damage-anchor" hidden></div></div>');
        mountDamageHUD();
        drawImpacts=impactPaint.mount();
        byId('gz-lobby').onclick=()=>send('lobby');
        byId('canvas-container').insertAdjacentHTML('beforeend','<div id="gz-reticle"></div><div id="gz-meter" hidden></div><div id="gz-health" role="img" hidden></div>');
    }
    byId('gz-mistSource').options[1].disabled=true;
    impactPaint.load();
    for(const b of modal.querySelectorAll('[data-impact]'))b.onclick=()=>{
        mistPage=b.dataset.impact==='mist';renderDamage();
    };
    byId('gz-close').onclick=byId('gz-done').onclick=close;
    modal.oncancel=e=>{e.preventDefault();window.toggleOptions()};
    for(const el of modal.querySelectorAll('[data-tab]')) el.onclick=()=>switchSection(el.dataset.tab);
    for(const el of modal.querySelectorAll('[data-grip]'))bindGrip(el);
    for(const el of modal.querySelectorAll('[data-setting]')){
        const key=el.dataset.setting;
        el.addEventListener(el.type==='range'||el.type==='color'?'input':'change',()=>{
            if(key==='fullscreen'){el.disabled=true;send('fullscreen:'+(el.checked?'on':'off'));return}
            p[key]=el.type==='checkbox'?el.checked:el.type==='range'?Number(el.value):el.value;
            render();save(['whiteShade','whiteTexture','whiteColor'].includes(key)?'quality':current);
        });
    }
    for(const button of modal.querySelectorAll('[data-status]')) button.onclick=()=>{
        p.healthOnly=button.dataset.status==='hp';
        render();save('status');
    };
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
        // In centered mode leave the hidden horizontal and roll settings intact.
        for(const key of visibleGripKeys())p[key]=defaults[key];
        render();save('view');
    };
    if(!lobby){
        // Keep the native slider under the pointer while revealing the scene.
        const endPreview=()=>modal.classList.remove('gz-adjusting');
        for(const el of modal.querySelectorAll('.gz-grip input[type=range],#gz-whiteTexture')){
            el.addEventListener('pointerdown',e=>{
                if(e.button===0 && (p.firstPerson || el.id==='gz-whiteTexture')) modal.classList.add('gz-adjusting');
            });
        }
        for(const event of ['pointerup','pointercancel','blur'])
            window.addEventListener(event,endPreview,true);
    }
    byId('gz-reset').onclick=()=>{
        if(current==='console'){practice?.submit('reset');return}
        releaseBinding();
        if(current==='appearance' && window.customWallpaper) requestPhoto('reset');
        if(current==='video'){p.frameRate=defaults.frameRate;p.mapQuality=defaults.mapQuality;p.healthOnly=defaults.healthOnly}
        if(current==='view') p.firstPerson=defaults.firstPerson;
        if(current==='keys') p.keys={...defaults.keys};
        for(const el of modal.querySelectorAll('[data-page="'+current+'"] [data-setting]')){
            const key=el.dataset.setting;
            if(current==='damage' && !!el.closest('#gz-mist-panel')!==mistPage)continue;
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
function visibleGripKeys(){
    return p.firstPerson && p.centerShot ? ['gunY','gunZ'] : ['gunX','gunY','gunZ','gunRoll'];
}
function render(){
    applyTheme();
    for(const button of modal.querySelectorAll('[data-map-level]'))
        button.setAttribute('aria-pressed',String(Number(button.dataset.mapLevel)===p.mapQuality));
    for(const button of modal.querySelectorAll('[data-status]'))
        button.setAttribute('aria-pressed',String((button.dataset.status==='hp')===p.healthOnly));
    byId('gz-shade-row').hidden=p.mapQuality!==4;
    byId('gz-color-row').hidden=p.mapQuality!==4;
    byId('gz-whiteTexture').closest('label').hidden=p.mapQuality!==4;
    byId('gz-map-note').textContent=mapNotes[p.mapQuality];
    const centered=p.firstPerson && p.centerShot;
    const view=p.firstPerson?'first':'third';
    for(const button of modal.querySelectorAll('[data-view]'))
        button.setAttribute('aria-pressed',String(button.dataset.view===view));
    byId('gz-center-options').hidden=!centered;
    modal.querySelector('.gz-grip').hidden=centered && !p.centerGun;
    for(const k of ['gunX','gunRoll'])byId('gz-'+k).closest('.gz-row').hidden=centered;
    byId('gz-grip-reset').textContent=centered?'重置位置':'重置位置和角度';
    byId('gz-view-key').textContent=Object.values(p.keys).includes('KeyV')?'请先在按键页解除 V 的绑定':'V';
    byId('gz-view-note').textContent=!p.firstPerson?'持枪设置仅在第一人称下生效。':
        centered && !p.centerGun?'开启显示居中枪械后可调位置。':'前后距离可填小数，正值推远，负值拉近。';
    byId('gz-grip-reset').disabled=visibleGripKeys().every(key=>p[key]===defaults[key]);
    for(const button of modal.querySelectorAll('[data-rate]'))
        button.setAttribute('aria-pressed',String(Number(button.dataset.rate)===p.frameRate));
    for(const el of modal.querySelectorAll('[data-setting]')){
        const key=el.dataset.setting;
        if(el.dataset.span){
            // Preserve the expanded span while dragging so the thumb stays under the pointer.
            const span=Math.max(Number(el.dataset.span),Math.ceil(Math.abs(p[key])));
            if((document.activeElement!==el && !el.matches(':active')) || span>Number(el.max)){
                el.min=-span;el.max=span;
            }
            const input=byId('gz-value-'+key);
            if(document.activeElement!==input)input.value=String(p[key]);
        }
        if(el.type==='checkbox') el.checked=key==='fullscreen'?window.localFullScreen:p[key];
        else el.value=p[key];
        if(el.type==='range'){
            el.style.setProperty('--pos',(el.value-el.min)/(el.max-el.min)*100+'%');
            if(['damageSize','damageGap','damageTime'].includes(key)){
                const text=key!=='damageTime'?p[key]+' px':(p[key]/10).toFixed(1)+' 秒';
                byId('gz-value-'+key).textContent=text;
                el.setAttribute('aria-valuetext',text);
                continue;
            }
            if(el.dataset.span){
                const side=key==='gunZ'?(p[key]<0?'拉近':'推远'):key==='gunY'?(p[key]<0?'下':'上'):(p[key]<0?'左':'右');
                const unit=key==='gunZ'?' cm':key==='gunRoll'?'°':'%';
                el.setAttribute('aria-valuetext',(p[key]?side:'')+Math.abs(p[key])+unit);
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
    renderDamage();
    drawReticle(byId('gz-demo'),true);
    updateSize();
}
document.addEventListener('DOMContentLoaded',mount);
})();
