// Shared by the lobby and the WASM loader. Only data enters the model archive.
(()=>{
'use strict';
const $=id=>document.getElementById(id);
const check=(ok,message='模型格式不兼容或文件损坏。')=>{if(!ok)throw Error(message)};
const get=async url=>{
    if(window.LGWeb)return window.LGWeb.asset(url);
    const r=await fetch(url,{cache:'no-store'});
    check(r.ok,'无法读取皮肤或 R-99 资源包，请刷新后重试。');
    return r.arrayBuffer();
};
const dv=b=>new DataView(b.buffer,b.byteOffset,b.byteLength);
const u32=(v,i)=>v.getUint32(i,true), u16=(v,i)=>v.getUint16(i,true);
const put=(v,i,n)=>v.setUint32(i,n,true);
const encoder=new TextEncoder(), decoder=new TextDecoder();
const folder='weapon/shotgun/', mg=folder+'machinegun02.elu', sg=folder+'shotgun01.elu', skin=folder+'local99.png';

// Reuse compressed records from the existing GunZ model pack. Only replace
// the two equipped meshes and their shared texture, without writing the MRS.
function archive(buffer){
    const b=new Uint8Array(buffer), v=dv(b), end=b.length-22;
    check(end>0 && u32(v,end)===0x06054b50,'需要随游戏提供的 R-99 模型包。');
    const start=u32(v,end+16), files=new Map();
    for(let i=start;i<end;){
        check(u32(v,i)===0x02014b50);
        const n=u16(v,i+28), next=i+46+n+u16(v,i+30)+u16(v,i+32);
        check(next<=end);
        files.set(decoder.decode(b.subarray(i+46,i+46+n)),b.subarray(i,next));
        i=next;
    }
    async function read(name){
        check(files.has(name),'未找到 R-99 模型或贴图。');
        const record=dv(files.get(name)), p=u32(record,42), off=p+30+u16(v,p+26)+u16(v,p+28);
        const raw=b.subarray(off,off+u32(record,20)),size=u32(record,24);
        check(size<=16*1024*1024);
        if(!u16(record,10))return raw;
        const stream=new Blob([raw]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
        const result=new Uint8Array(await new Response(stream).arrayBuffer());
        check(result.length===size);
        return result;
    }
    function replace(changes){
        const body=[b.subarray(0,start)];
        let offset=start;
        const table=Uint32Array.from({length:256},(_,x)=>{
            for(let i=0;i<8;i++)x=(x>>>1)^((x&1)?0xedb88320:0);
            return x;
        });
        for(const [name,data] of changes){
            const key=encoder.encode(name), rec=new Uint8Array(46+key.length), d=dv(rec);
            let crc=-1;
            for(const byte of data)crc=(crc>>>8)^table[(crc^byte)&255];
            put(d,0,0x02014b50);rec[4]=rec[6]=20;
            put(d,16,~crc);put(d,20,data.length);put(d,24,data.length);
            rec[28]=key.length;put(d,42,offset);rec.set(key,46);
            files.set(name,rec);
            body.push(new Uint8Array([80,75,3,4]),rec.subarray(6,32),key,data);
            offset+=30+key.length+data.length;
        }
        const tail=b.slice(end), t=dv(tail);
        put(t,12,[...files.values()].reduce((s,r)=>s+r.length,0));put(t,16,offset);
        return new Blob([...body,...files.values(),tail]).arrayBuffer();
    }
    check(files.has(mg)&&files.has(sg)&&files.has(skin),'需要随游戏提供的 R-99 模型包。');
    return {read,replace};
}

const cross=([x,y,z],[a,b,c])=>[y*c-z*b,z*a-x*c,x*b-y*a];
const unit=v=>{const n=Math.hypot(...v)||1;return v.map(x=>x/n)};
const minus=(a,b)=>a.map((x,i)=>x-b[i]);
const normal=(a,b,c)=>unit(cross(minus(b,a),minus(c,a)));
function bounds(points){
    const lo=[Infinity,Infinity,Infinity], hi=lo.map(x=>-x);
    for(const p of points)for(let i=0;i<3;i++){
        check(Number.isFinite(p[i]));
        lo[i]=Math.min(lo[i],p[i]);hi[i]=Math.max(hi[i],p[i]);
    }
    return {size:minus(hi,lo),mid:hi.map((x,i)=>(x+lo[i])/2),lo,hi};
}
function nodeMatrix(n){
    if(n.matrix)return new DOMMatrix(n.matrix);
    const [x,y,z,w]=n.rotation||[0,0,0,1];
    return new DOMMatrix().translate(...(n.translation||[0,0,0])).multiply(new DOMMatrix([
        1-2*(y*y+z*z),2*(x*y+w*z),2*(x*z-w*y),0,
        2*(x*y-w*z),1-2*(x*x+z*z),2*(y*z+w*x),0,
        2*(x*z+w*y),2*(y*z-w*x),1-2*(x*x+y*y),0, 0,0,0,1
    ])).scale(...(n.scale||[1,1,1]));
}
async function bitmap(bytes){
    check(bytes.length && bytes.length<=32*1024*1024);
    const png=bytes[0]===137&&bytes[1]===80&&bytes[2]===78&&bytes[3]===71;
    check(png||(bytes[0]===255&&bytes[1]===216),'仅支持内嵌 PNG 或 JPG 贴图。');
    if(png)check(dv(bytes).getUint32(16)<=8192 && dv(bytes).getUint32(20)<=8192);
    const image=await createImageBitmap(new Blob([bytes],{type:png?'image/png':'image/jpeg'}));
    check(image.width*image.height<=33554432,'贴图分辨率过高。');
    return image;
}
function canvas(size){
    const c=document.createElement('canvas');c.width=c.height=size;return c;
}
// Static GLB 2.0. No fetching URIs, running extensions or reading sibling files.
async function glb(buffer){
    const v=new DataView(buffer);
    check(buffer.byteLength>=28 && u32(v,0)===0x46546c67 && u32(v,4)===2 && u32(v,8)===buffer.byteLength &&
        u32(v,16)===0x4e4f534a,'需要二进制 GLB 2.0 模型。');
    const len=u32(v,12), bin=28+len;
    check(len<8*1024*1024 && bin<buffer.byteLength && u32(v,bin-4)===0x004e4942);
    const g=JSON.parse(decoder.decode(new Uint8Array(buffer,20,len)));
    function view(index){
        const a=g.bufferViews[index],off=a.byteOffset??0;
        check(a.buffer===0 && Number.isInteger(off) && off>=0 && a.byteLength>0 && bin+off+a.byteLength<=buffer.byteLength);
        return new Uint8Array(buffer,bin+off,a.byteLength);
    }
    function accessor(i,k){
        const a=g.accessors[i],type=a.componentType,width=({5121:1,5123:2,5125:4,5126:4})[type];
        check(width && a.type===['','SCALAR','VEC2','VEC3'][k] && !a.sparse && a.count>0 && a.count<=180000);
        const data=dv(view(a.bufferView)),stride=g.bufferViews[a.bufferView].byteStride||width*k;
        const read=(n,c=0)=>{
            const p=(a.byteOffset||0)+stride*n+width*c;
            const x=type===5126?data.getFloat32(p,true):width===1?data.getUint8(p):width===2?u16(data,p):u32(data,p);
            check(Number.isFinite(x));return a.normalized?x/(2**(width*8)-1):x;
        };
        return {count:a.count,read,vec:n=>Array.from({length:k},(_,c)=>read(n,c))};
    }
    const points=[],normals=[],faces=[],uv=[],materials=new Map(),seen=new Set();
    let muzzle;
    function visit(id,parent,depth){
        check(!seen.has(id)&&seen.size<4096&&depth<80);seen.add(id);
        const n=g.nodes[id], m=parent.multiply(nodeMatrix(n));
        if(n.extras?.gunzMuzzle?.length===3 && n.extras.gunzMuzzle.every(Number.isFinite))muzzle=n.extras.gunzMuzzle;
        for(const child of n.children||[])visit(child,m,depth+1);
        if(n.mesh==null)return;
        const inv=m.inverse();
        const mirror=m.m11*(m.m22*m.m33-m.m32*m.m23)-m.m21*(m.m12*m.m33-m.m32*m.m13)+m.m31*(m.m12*m.m23-m.m22*m.m13)<0;
        for(const part of g.meshes[n.mesh].primitives){
            check((part.mode??4)===4 && !part.extensions?.KHR_draco_mesh_compression,'请导出未压缩的三角网格 GLB。');
            const a=part.attributes,pos=accessor(a.POSITION,3);
            const norm=a.NORMAL!=null?accessor(a.NORMAL,3):null;
            const tex=a.TEXCOORD_0!=null?accessor(a.TEXCOORD_0,2):null;
            const idx=part.indices!=null?accessor(part.indices,1):null;
            const base=points.length,count=idx?.count??pos.count;
            check(base+pos.count<=65000 && count%3===0 && faces.length+count/3<=60000,'模型过大，请精简至 6 万个三角形和 6.5 万个顶点以内。');
            if(!materials.has(part.material))materials.set(part.material,materials.size);
            for(let i=0;i<pos.count;i++){
                const p=m.transformPoint(new DOMPoint(...pos.vec(i)));
                points.push([p.x,p.y,p.z]);
                if(norm){
                    const [x,y,z]=norm.vec(i);
                    const t=unit([inv.m11*x+inv.m12*y+inv.m13*z,inv.m21*x+inv.m22*y+inv.m23*z,inv.m31*x+inv.m32*y+inv.m33*z]);
                    normals.push(t.every(Number.isFinite)?t:null);
                }else normals.push(null);
                const [u,w]=tex?tex.vec(i):[.5,.5];
                check(Math.max(Math.abs(u),Math.abs(w))<10000);
                uv.push([u,w,materials.get(part.material)]);
            }
            for(let i=0;i<count;i+=3){
                const f=(mirror?[0,2,1]:[0,1,2]).map(j=>idx?idx.read(i+j):i+j);
                check(f.every(k=>Number.isInteger(k)&&k>=0&&k<pos.count));
                faces.push(f.map(k=>k+base));
            }
        }
    }
    for(const root of g.scenes[g.scene??0].nodes)visit(root,new DOMMatrix(),0);
    check(faces.length && materials.size<=64,'模型为空或材质数量超过 64 个。');
    const cols=Math.ceil(Math.sqrt(materials.size)),atlas=canvas(2048),ctx=atlas.getContext('2d');
    const cell=Math.floor(atlas.width/cols),pad=cols>1?2:0,w=cell-2*pad;
    for(const [key,i] of materials){
        const mat=g.materials?.[key],pbr=mat?.pbrMetallicRoughness,old=mat?.extensions?.KHR_materials_pbrSpecularGlossiness;
        const factor=pbr?.baseColorFactor||old?.diffuseFactor||[1,1,1];
        const ref=pbr?.baseColorTexture??old?.diffuseTexture;
        const x=i%cols*cell+pad,y=Math.floor(i/cols)*cell+pad;
        ctx.fillStyle='rgb('+factor.slice(0,3).map(v=>Math.round(255*Math.pow(v,1/2.2))).join(',')+')';
        ctx.fillRect(x,y,w,w);
        if(ref){
            const img=g.images[g.textures[ref.index].source];
            check(img.bufferView!=null,'请将所有贴图嵌入 GLB。');
            const image=await bitmap(view(img.bufferView));
            ctx.globalCompositeOperation='multiply';ctx.drawImage(image,x,y,w,w);
            ctx.globalCompositeOperation='source-over';image.close();
        }
    }
    if(cols>1)for(const t of uv){
        for(let k=0;k<2;k++){
            const offset=k?Math.floor(t[2]/cols):t[2]%cols;
            const u=t[k]<-.001||t[k]>1.001?t[k]-Math.floor(t[k]):Math.max(0,Math.min(1,t[k]));
            t[k]=(offset*cell+pad+.5+u*(w-1))/atlas.width;
        }
    }
    return {points,normals,faces,uv,atlas,muzzle};
}
function fit(raw,choice){
    const {size}=bounds(raw.points);
    const longest=size.indexOf(Math.max(...size));
    const axis=choice.axis||[2,4,5][longest];
    function rotate([x,y,z]){
        let [a,b,c]=[null,[z,y,-x],[-z,y,x],[x,z,-y],[x,-z,y],[x,y,z],[-x,y,-z]][axis];
        for(let i=0;i<choice.roll;i++)[a,b]=[-b,a];
        return [a,b,c];
    }
    const points=raw.points.map(rotate),box=bounds(points);
    check(box.size.every(Number.isFinite) && box.mid.every(Number.isFinite));
    check(box.size[2]>1e-6 && Math.max(...box.size)<=box.size[2]*2,'请选取沿枪管的方向。');
    const tagged=axis===5 && !choice.roll && raw.muzzle && raw.muzzle.every((x,j)=>Math.abs(x)<=box.size[2] && Math.abs(x-box.mid[j])<=box.size[2]);
    // MD3 conversions carry a muzzle tag and use their original grip origin.
    const k=(tagged?75:96)/box.size[2]*choice.scale/100;
    const front=points.filter(p=>p[2]<=box.lo[2]+box.size[2]*.04);
    const muzzle=tagged?raw.muzzle:[0,bounds(front).mid[1],box.lo[2]];
    const shift=tagged?[0,5,-5.5*k]:[-box.mid[0]*k,12-muzzle[1]*k,-box.lo[2]*k-68*choice.scale/100];
    const move=p=>p.map((x,j)=>{
        const value=x*k+shift[j];
        check(Number.isFinite(value) && Math.abs(value)<1000);
        return value;
    });
    return {...raw,previewScale:choice.scale/100,points:points.map(move),normals:raw.normals.map(n=>n&&rotate(n)),muzzle:move(muzzle)};
}
// The existing v5007 ELU supplies its material, grip transform and dummy nodes.
const geom=16+588*2;
function layout(bytes){
    const d=dv(bytes);
    check(u32(d,4)===0x5007 && u32(d,8)===2 && u32(d,12)===3);
    const n=u32(d,geom+252), v=geom+256, f=v+n*12+4, count=u32(d,f-4);
    check(n>0&&n<=65000&&count<=60000&&f+104*count+12<bytes.length);
    return {d,n,v,f,count,end:f+104*count+12};
}
function r99(bytes,atlas){
    const {d,n,v,f,count}=layout(bytes), points=[],uv=[],normals=[],faces=[];
    const vec=(p,len=3)=>Array.from({length:len},(_,j)=>d.getFloat32(p+4*j,true));
    for(let i=0;i<n;i++)points.push(vec(v+12*i));
    for(let i=0;i<count;i++){
        const p=f+56*i;
        faces.push([0,1,2].map(j=>{
            const index=u32(d,p+4*j);
            uv[index]=vec(p+12+12*j,2);
            normals[index]=vec(f+56*count+i*48+12+12*j);
            return index;
        }));
    }
    return {points,uv,normals,faces,atlas,muzzle:[0,12.96,-70]};
}
// The engine expands every triangle to three 16-bit vertex indices.
// Keep each draw below the index limit, even for high-poly imports.
function elu(source,model){
    const limit=20000;
    if(model.faces.length<=limit)return mesh(source,model);
    const chunks=[];
    for(let i=0;i<model.faces.length;i+=limit){
        const ids=[],remap=new Map();
        const faces=model.faces.slice(i,i+limit).map(face=>face.map(k=>{
            if(!remap.has(k)){remap.set(k,ids.length);ids.push(k)}
            return remap.get(k);
        }));
        const part={faces,muzzle:model.muzzle};
        for(const field of ['points','uv','normals'])part[field]=ids.map(k=>model[field][k]);
        const data=mesh(source,part),end=layout(data).end;
        if(!i)chunks.push(data.subarray(0,end));
        else{
            data.fill(0,geom,geom+40);
            data.set(encoder.encode('weapon_part_'+i),geom);
            chunks.push(data.subarray(geom,end));
        }
        if(i+limit>=model.faces.length)chunks.push(data.subarray(end));
    }
    const result=new Uint8Array(chunks.reduce((n,b)=>n+b.length,0));
    let offset=0;
    for(const chunk of chunks){result.set(chunk,offset);offset+=chunk.length}
    put(dv(result),12,chunks.length+1);
    return result;
}
function mesh(source,model){
    const {points,normals,uv,faces,muzzle}=model;
    const {v,end}=layout(source),f=v+points.length*12+4,tail=f+104*faces.length+12;
    const bytes=new Uint8Array(tail+source.length-end),d=dv(bytes);
    bytes.set(source.subarray(0,v));bytes.set(source.subarray(end),tail);
    function vec(p,a){for(let j=0;j<3;j++)d.setFloat32(p+4*j,a[j]??0,true)}
    put(d,v-4,points.length);put(d,f-4,faces.length);
    points.forEach((point,i)=>vec(v+12*i,point));
    faces.forEach((face,i)=>{
        const p=f+56*i,n=f+56*faces.length+48*i;
        const fn=normal(...face.map(k=>points[k]));
        vec(n,fn);put(d,p+52,1);
        face.forEach((k,j)=>{
            put(d,p+4*j,k);vec(p+12+12*j,[uv[k][0],uv[k][1],0]);
            vec(n+12+12*j,normals[k]||fn);
        });
    });
    for(let p=tail;p<bytes.length;){
        if(decoder.decode(bytes.subarray(p,p+12))==='muzzle_flash')vec(p+128,muzzle);
        const q=p+256+12*u32(d,p+252);
        p=q+16+104*u32(d,q);
    }
    return bytes;
}
async function load(choice,files,pack){
    const index=files.indexOf(choice.id);
    check(index>=0 || ['r99','auto'].includes(choice.id));
    if(/\.glb$/i.test(choice.id)){
        check(index>=0);
        const raw=await glb(await get('/weapon-file/'+index+'.bin'));
        return {raw,model:fit(raw,choice)};
    }
    const tex=index<0?await pack.read(skin):new Uint8Array(await get('/weapon-file/'+index+'.bin'));
    const img=await bitmap(tex),atlas=canvas(2048);
    atlas.getContext('2d').drawImage(img,0,0,2048,2048);img.close();
    return {model:r99(await pack.read(mg),atlas)};
}
async function patch(buffer,{choice,files}){
    const pack=archive(buffer);
    const {model}=await load(choice,files,pack);
    const machine=await pack.read(mg),shotgun=(await pack.read(sg)).slice();
    shotgun.set(machine.subarray(16,604),16);
    const changes=[[sg,elu(shotgun,model)],[mg,elu(machine,model)]];
    if(choice.id!=='r99'){
        const blob=await new Promise(done=>model.atlas.toBlob(done,'image/png'));
        changes.push([skin,new Uint8Array(await blob.arrayBuffer())]);
    }
    const result=await pack.replace(changes);
    window.weaponLoaded=choice.id;
    return result;
}
if(window.LGWeb ? !window.LGWeb.lobby : location.pathname!=='/Lobby.html'){
    const state=window.localWeapons, fetchAsset=window.gunzFetchLocal;
    if(state && !['auto','stock'].includes(state.choice.id)){
        window.gunzFetchLocal=async url=>{
            const buffer=await fetchAsset(url);
            if(url!=='/game-data/model_ogz.mrs')return buffer;
            try{return await patch(buffer,state)}
            catch(e){
                console.error('Weapon skin',e);
                const warning=document.createElement('p');
                warning.textContent='枪械皮肤加载失败，已使用默认模型。请回大厅检查文件。';
                warning.style.cssText='position:fixed;top:8%;left:10%;padding:12px;background:#151515;color:white;z-index:20000';
                document.body.append(warning);setTimeout(()=>warning.remove(),7000);
                return buffer;
            }
        };
    }
    return;
}
// Orbit a copy of the exact fitted mesh, including the baked color texture.
function viewer(c){
    const gl=c.getContext('webgl',{antialias:true,alpha:true,preserveDrawingBuffer:true});
    if(!gl)return null;
    const program=gl.createProgram();
    function shader(type,src){
        const s=gl.createShader(type);gl.shaderSource(s,src);gl.compileShader(s);
        check(gl.getShaderParameter(s,gl.COMPILE_STATUS));gl.attachShader(program,s);
    }
    shader(gl.VERTEX_SHADER,`
        attribute vec3 pos,nor;
        attribute vec2 coord;
        uniform vec2 angle;
        varying vec2 uv;
        varying vec3 normal;
        vec3 turn(vec3 p){
            float a=angle.x,b=angle.y;
            vec3 q=vec3(p.x*cos(a)+p.z*sin(a),p.y,p.z*cos(a)-p.x*sin(a));
            return vec3(q.x,q.y*cos(b)-q.z*sin(b),q.z*cos(b)+q.y*sin(b));
        }
        void main(){
            vec3 q=turn(pos);
            gl_Position=vec4(q.x*0.83,q.y*1.556,-q.z*.52,1.);
            normal=turn(nor);uv=coord;
        }`);
    shader(gl.FRAGMENT_SHADER,`
        precision mediump float;
        varying vec2 uv;
        varying vec3 normal;
        uniform sampler2D tex;
        void main(){
            vec3 n=normalize(normal);
            float light=.76+.54*max(0.,dot(n,normalize(vec3(-.4,.85,.7))));
            float rim=pow(1.-abs(n.z),3.);
            vec3 color=texture2D(tex,uv).rgb*light+vec3(.07,.1,.13)*rim;
            gl_FragColor=vec4(color,1.);
        }`);
    gl.linkProgram(program);check(gl.getProgramParameter(program,gl.LINK_STATUS));
    gl.useProgram(program);gl.enable(gl.DEPTH_TEST);
    gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer());
    for(const [name,n,offset] of [['pos',3,0],['nor',3,12],['coord',2,24]]){
        const attr=gl.getAttribLocation(program,name);
        gl.enableVertexAttribArray(attr);gl.vertexAttribPointer(attr,n,gl.FLOAT,false,32,offset);
    }
    gl.bindTexture(gl.TEXTURE_2D,gl.createTexture());
    const angle=gl.getUniformLocation(program,'angle');
    let yaw,pitch,count=0;
    function draw(){
        gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
        gl.uniform2f(angle,yaw,pitch);if(count)gl.drawArrays(gl.TRIANGLES,0,count);
    }
    c.onpointerdown=e=>c.setPointerCapture(e.pointerId);
    c.onpointermove=e=>{
        if(!c.hasPointerCapture(e.pointerId))return;
        yaw+=e.movementX*.012;pitch=Math.max(-1.5,Math.min(1.5,pitch+e.movementY*.012));draw();
    };
    return model=>{
        yaw=1.28;pitch=.21;count=0;
        if(!model){draw();return}
        const {points,normals,faces,atlas,uv}=model,{mid,size}=bounds(points),scale=(model.previewScale||1)*2/Math.max(size[0],size[1]*2,size[2]);
        const vertices=new Float32Array(faces.length*24);
        for(const face of faces){
            const fn=normal(...face.map(k=>points[k]));
            for(const i of face){
                vertices.set([...minus(points[i],mid).map(x=>x*scale),...(normals[i]||fn),uv[i][0],uv[i][1]],8*count++);
            }
        }
        gl.bufferData(gl.ARRAY_BUFFER,vertices,gl.STATIC_DRAW);
        gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,atlas);
        gl.generateMipmap(gl.TEXTURE_2D);
        draw();
    };
}
const send=msg=>window.webkit.messageHandlers.gameHost.postMessage(msg);
let state,draft,raw,preview,serial=0,base;
const names={auto:'跟随资源设置',stock:'原版枪械',r99:'R-99'};
const name=id=>names[id]||id.replace(/\.[^.]+$/,'');
const active=()=>$('dialog').open&&!$('armory').hidden;
function message(text,error=false){
    $('weaponStatus').textContent=text;$('weaponStatus').dataset.error=String(error);
}
function list(){
    const ids=['auto','stock','r99',...state.files];
    $('weaponCount').textContent=String(ids.length).padStart(2,'0');
    $('weaponList').replaceChildren(...ids.map(id=>{
        const b=document.createElement('button');
        b.innerHTML='<strong></strong><small></small>';
        b.firstChild.textContent=name(id);b.title=id.includes('.')?id:name(id);
        b.lastChild.textContent=id===state.choice.id?'已用':names[id]?'内置':id.split('.').pop().toUpperCase();
        b.setAttribute('aria-pressed',String(id===draft?.id));
        b.onclick=()=>choose(id);
        return b;
    }));
}
function show(model){
    if(!model && !preview)return;
    try{
        preview??=viewer($('weaponCanvas'));
        preview?.(model);
    }catch{preview=null}
    $('weaponCaption').textContent=model?(preview?'拖动旋转 · '+model.faces.length.toLocaleString()+' 个三角形':'当前设备无法预览'):'';
}
function fitted(){
    $('weaponSize').textContent=draft.scale+'%';
    try{
        show(fit(raw,draft));$('weaponApply').disabled=false;
        message('主副武器均使用此模型。请将枪口调向左侧，握把朝下。');
    }catch(e){message(e.message,true);$('weaponApply').disabled=true}
}
async function choose(id){
    const ticket=++serial;
    draft={axis:0,roll:0,scale:100,...(id===state.choice.id?state.choice:state.profiles?.[id]),id};
    raw=null;list();show(null);$('weaponCaption').textContent='';
    $('weaponFit').hidden=true;$('weaponApply').disabled=true;
    const stock=id==='stock'||(id==='auto'&&(!$('toggle').checked||!catalog.overrides.includes('model_ogz.mrs')));
    $('weaponStage').hidden=stock;
    if(stock){
        message(id==='stock'?'恢复原版霰弹枪和机枪外观。其他资源保持当前设置。':'根据资源设置，当前使用原版枪械。');
        $('weaponApply').disabled=false;return;
    }
    message('正在载入模型…');
    try{
        base??=get('/weapon-base.mrs').then(archive);
        const pack=await base;
        if(serial!==ticket)return;
        const data=await load(draft,state.files,pack);
        if(serial!==ticket)return;
        if(data.raw){
            raw=data.raw;
            $('weaponAxis').selectedIndex=draft.axis;$('weaponScale').value=draft.scale;
            $('weaponFit').hidden=false;fitted();
        }else{
            show(data.model);$('weaponApply').disabled=false;
            message(id==='auto'?'随资源替换开关切换。开启时副武器使用 R-99。':'主副武器均使用此外观，射速、伤害和动作保持不变。');
        }
    }catch(e){
        if(serial===ticket){base=null;message('载入失败 · '+e.message,true)}
    }
}
window.renderWeapons=data=>{
    if(!data)return;
    const changed=JSON.stringify(data.files)!==JSON.stringify(state?.files) || data.choice.id!==state?.choice.id;
    state=data;
    $('weapon').hidden=false;
    $('weaponName').textContent=name(state.choice.id);
    $('weapon').title='枪械皮肤 · '+name(state.choice.id);
    if(active() && changed)choose(state.choice.id);
};
window.openWeapons=()=>{choose(state.choice.id);$('weaponList').querySelector('[aria-pressed=true]')?.scrollIntoView({block:'nearest'})};
window.weaponReply=(data,id,error)=>{
    if(error){message(error,true);return}
    if(id==='selected'){
        $('dialog').close();window.renderWeapons(data);
        notify('已使用 · '+name(data.choice.id));$('play').focus();return;
    }
    if(active()){state=data;choose(id);$('weaponList').querySelector('[aria-pressed=true]')?.scrollIntoView({block:'nearest'})}
    else window.renderWeapons(data);
};
$('dialog').addEventListener('close',()=>{serial++;raw=base=null;show(null)});
$('weaponRoll').onclick=()=>{draft.roll=(draft.roll+1)%4;fitted()};
$('weaponAxis').onchange=e=>{draft.axis=e.target.selectedIndex;fitted()};
$('weaponScale').oninput=e=>{draft.scale=Number(e.target.value);fitted()};
$('weaponOpen').onclick=()=>send('weapons');
$('weaponImport').onclick=()=>send('weapon-import');
$('weaponApply').onclick=()=>send('weapon:'+JSON.stringify(draft));
})();
