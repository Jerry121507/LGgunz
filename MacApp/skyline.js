// A locally drawn dusk skyline for maps without a preview.
(()=>{
const canvas=document.getElementById('sky'), c=canvas.getContext('2d');
const rect=(x,y,w,h,color)=>{c.fillStyle=color;c.fillRect(x,y,w,h)};
function shape(color,...pts) {
    c.beginPath();c.moveTo(...pts[0]);for(const p of pts.slice(1))c.lineTo(...p);
    c.closePath();c.fillStyle=color;c.fill();
}
function line(col,w,x,y,u,v){
    c.strokeStyle=col;c.lineWidth=w;c.beginPath();c.moveTo(x,y);c.lineTo(u,v);c.stroke();
}
function disc(x,y,r,ink){c.beginPath();c.arc(x,y,r,0,Math.PI*2);c.fillStyle=ink;c.fill()}
function gradient(g,stops){stops.forEach(([p,col])=>g.addColorStop(p,col));return g}
function draw(){
    const scale=Math.min(2,devicePixelRatio);
    canvas.width=innerWidth*scale;canvas.height=innerHeight*scale;
    c.setTransform(canvas.width/1280,0,0,canvas.height/800,0,0);
    let seed=217;
    const rand=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296);
    rect(0,0,1280,800,gradient(c.createLinearGradient(0,0,0,800),[[0,'#152d50'],[.27,'#597b9b'],[.41,'#cd9791'],[.53,'#ffb476'],[.69,'#e28e61'],[1,'#203044']]));
    for(let i=0;i<130;i++)disc(rand()*1280,rand()*250,rand()*.95,'#fffada88');
    rect(0,0,1280,800,gradient(c.createRadialGradient(832,378,8,832,378,430),[[0,'#fff4bf'],[.19,'#ffcc7ead'],[.55,'#ff986349'],[1,'#ff996000']]));
    disc(832,378,60,'#ffefbf');
    for(let i=0;i<56;i++){
        const x=rand()*1440-160,y=rand()*300+105,w=rand()*310+45,h=rand()*13+2;
        const tint=y>310?'#ffa8764d':y>215?'#ffb59244':'#9db3c52b';
        shape(tint,[x,y],[x+w*.31,y-h*.4],[x+w*.47,y-h],[x+w*.57,y-h*.8],[x+w*.74,y-h*.7],[x+w,y-h*.6],[x+w*.44,y+h*.16]);
        line('#ffc19235',1.5,x+w*.35,y+3,x+w,y-h*.5);
    }
    for(let layer=0;layer<3;layer++){
        const color=['#ab777990','#71677bb5','#535877'][layer];
        const pts=[[0,800]];
        for(let x=0;x<=1320;x+=30)pts.push([x,440+layer*34+rand()*36-100*Math.abs(Math.sin((x-834)*.0037))]);
        shape(color,...pts,[1320,800]);
    }
    function facade(x,y,w,h,tint,shade,step) {
        rect(x,y,w,h,tint);rect(x+w*.73,y,w*.27,h,shade);
        rect(x-2,y,w+4,3,shade);
        for(let j=0;j<w/step-1;j++){
            for(let k=0;k<Math.min(h,210)/step-1;k++){
                const wx=x+step*.48+j*step,wy=y+8+k*step;
                rect(wx,wy,step*.33,step*.52,rand()>.76?'#ffba71aa':'#121b3359');
            }
        }
    }
    function city(y,step,front,side,roof){
        for(let x=-15;x<1290;){
            const w=(rand()*4+2)*step,h=rand()*step*4+step*1.6;
            const top=y-h-(1-Math.exp(-Math.abs(x-800)/400))*105;
            facade(x,top,w,h+180,front,side,step);
            if(rand()>.16)shape(roof,[x-5,top],[x+w*.22,top-step],[x+w*.79,top-step],[x+w+5,top]);
            if(rand()>.45)rect(x+w*.25,top-step*1.6,step*.3,step*1.55,side);
            x+=w-2;
        }
    }
    city(514,8,'#67617a','#56546d','#4d4961');
    // Clock tower, belfry and spire
    function tower(x,y,s){
        c.save();c.translate(x,y);c.scale(s,s);
        const dark='#17253a',wall='#343a50',light='#63505a';
        rect(-34,4,68,337,wall);rect(-34,4,12,337,light);
        rect(22,4,12,337,dark);rect(-35,4,2,337,'#efa671');
        for(const z of [-19,0,19]){
            disc(z,28,5,dark);rect(z-5,28,10,26,dark);rect(z-4,32,1,18,'#ffc07988');
            rect(z-4,134,8,60,dark);
        }
        for(const z of [0,56,62,118,123,204]){
            rect(-39,z,78,5,dark);rect(-39,z,58,1,'#ae7757');
        }
        disc(0,92,23,dark);disc(0,92,19,'#ffcd81');disc(0,92,16,'#503c40');
        for(let k=0;k<12;k++)disc(13*Math.cos(k*Math.PI/6),92+13*Math.sin(k*Math.PI/6),1,'#ffc474');
        line('#ffe5a7',1.9,0,92,-7,84);line('#ffe5a7',1.5,0,92,10,87);
        shape(dark,[-45,0],[-21,-30],[-5,-83],[0,-110],[6,-82],[23,-30],[45,0]);
        shape('#575067',[-45,0],[-21,-30],[0,-110],[-9,-26],[-16,0]);
        line('#ffc586',1,-45,0,-21,-30);
        line(dark,2,0,-138,0,-85);disc(0,-110,4,dark);
        for(let j of [-35,35]){rect(j-3,-26,6,26,dark);shape(dark,[j-6,-23],[j,-49],[j+6,-23])}
        c.restore();
    }
    tower(562,359,.57);tower(994,267,.99);
    city(601,15,'#343c56','#2a3249','#222e47');
    for(const [x,y,w] of [[455,435,98],[1108,417,123],[1207,391,100],[623,516,70]]){
        facade(x,y,w,300,'#233047','#1c273f',24);
        shape('#172338',[x-9,y],[x+10,y-35],[x+w-11,y-35],[x+w+10,y]);
        rect(x+18,y-53,10,31,'#18273c');rect(x+15,y-55,16,5,'#18273c');
    }
    city(755,23,'#17243b','#101e33','#122037');
    const ink='#0b1b2e';
    for(let i=0;i<9;i++){
        const x=635+rand()*132,y=215+rand()*81,w=4+rand()*7;
        shape('#233249',[x-w,y-3],[x-3,y-2],[x,y+1],[x+3,y-3],[x+w,y-5],[x+3,y-1],[x,y+4]);
    }
    for(const [x,y] of [[412,315],[1211,218]]){
        rect(x,y,7,312,ink);rect(x-34,y+19,75,5,ink);
        for(let j=-24;j<=32;j+=14)rect(x+j,y+10,4,12,ink);
        for(let j=0;j<3;j++){
            c.beginPath();c.moveTo(x-23+j*20,y+11);c.quadraticCurveTo(x+(x>800?135:-212),y+196-30*j,x+(x>800?300:-525),y-75);
            c.lineWidth=1.6;c.strokeStyle=ink;c.stroke();
        }
    }
    shape(ink,[0,460],[280,384],[533,540],[535,800],[0,800]);
    shape(ink,[1158,480],[1280,420],[1280,800],[1010,800]);
}
draw();window.addEventListener('resize',draw);
})();
