// VERSION and FILES are generated from the exact assets in this build.
const root=self.registration.scope;
const prefix='lggunz:'+root+':';
const name=prefix+VERSION;
const url=key=>new URL(key,root).href;
async function verified(key,response){
    if(!response.ok)throw Error(key);
    const bytes=await response.arrayBuffer();
    if(bytes.byteLength!==FILES[key])throw Error(key);
    const digest=new Uint8Array(await crypto.subtle.digest('SHA-256',bytes));
    const hash=Array.from(digest,x=>x.toString(16).padStart(2,'0')).join('');
    if(hash!==HASHES[key])throw Error(key);
    const headers=new Headers(response.headers);
    headers.delete('content-encoding');
    headers.delete('content-length');
    return new Response(bytes,{headers});
}
self.addEventListener('activate',event=>event.waitUntil((async()=>{
    for(const key of await caches.keys()){
        if(key.startsWith(prefix)&&key!==name)await caches.delete(key);
    }
    await self.clients.claim();
})()));
// Normalize only the two page routes. Search params still reach the game.
self.addEventListener('fetch',event=>{
    const req=event.request;
    if(req.method!=='GET'||!req.url.startsWith(root)||req.headers.has('Range'))return;
    const path=decodeURIComponent(req.url.slice(root.length).split('?')[0])||'index.html';
    if(!Object.hasOwn(FILES,path))return;
    event.respondWith((async()=>{
        const cache=await caches.open(name);
        const hit=await cache.match(url(path));
        if(hit)return hit;
        const result=await fetch(req);
        if(result.ok && /^(game-data|outfits|overrides|weapon-file)\//.test(path)){
            try{await cache.put(url(path),await verified(path,result.clone()))}catch{}
        }
        return result;
    })());
});
let installing;
async function syncFiles(port,install){
    const cache=await caches.open(name);
    const total=Object.values(FILES).reduce((a,b)=>a+b,0);
    const cached=new Set((await cache.keys()).map(req=>req.url));
    const missing=Object.keys(FILES).filter(key=>!cached.has(url(key)));
    let done=total-missing.reduce((n,key)=>n+FILES[key],0);
    const report=()=>port.postMessage({done,total,complete:done===total});
    report();
    if(!install||!missing.length)return;
    async function next(){
        while(missing.length){
            const key=missing.shift();
            const r=await fetch(url(key),{cache:'reload'});
            await cache.put(url(key),await verified(key,r));
            done+=FILES[key];
            report();
        }
    }
    await Promise.all([next(),next(),next()]);
}
self.addEventListener('message',event=>{
    const port=event.ports[0];
    if(!port||!['status','install'].includes(event.data))return;
    const task=async()=>{
        try{
            if(installing)await installing;
            if(event.data==='install'){
                installing=syncFiles(port,true).finally(()=>{installing=null});
                await installing;
            }else await syncFiles(port,false);
        }catch{port.postMessage({error:true})}
    };
    event.waitUntil(task());
});
