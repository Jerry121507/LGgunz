"""Read the same local MRS, ZIP and ELU resources as the native host, without extraction."""
import io
import re
import struct
import zipfile
import zlib
from pathlib import Path

M = 1024*1024
BASE = 'Model/woman-base.mrs'
TARGET = 'sasuke_drancer.zip'
TEXTURES = ('.dds','.bmp','.tga','.jpg','.jpeg','.png')
DECODE = bytes((~((x >> 3) | (x << 5))) & 255 for x in range(256))

def check(ok, msg='资源损坏或不兼容'):
    if not ok:
        raise ValueError(msg)

def regular(root, file):
    try:
        return (file.is_file() and not file.is_symlink() and file.resolve() == file.absolute()
                and root in file.resolve().parents)
    except (OSError, RuntimeError):
        return False

def bounded(root, file, limit=128*M):
    check(regular(root,file) and 0 < file.stat().st_size <= limit, '文件已移走或大小超限')
    return file.read_bytes()

def word(b, p):
    return struct.unpack_from('<H', b, p)[0]

def long(b, p):
    return struct.unpack_from('<I', b, p)[0]

def put(b, p, n):
    struct.pack_into('<I', b, p, n)

class Archive:
    def __init__(self, data, limit=256*M):
        check(22 <= len(data) <= 128*M)
        self.data = data
        kind = long(data,0)
        check(kind in (0x04034b50,0x85840000,0xdfe7a57d))
        def header(pos,size):
            check(0 <= pos <= len(data)-size)
            part=data[pos:pos+size]
            return part.translate(DECODE) if kind==0xdfe7a57d else part
        end=len(data)-22
        if kind==0x04034b50:
            end=data.rfind(b'PK\x05\x06',max(0,len(data)-65557))
        footer=header(end,22)
        count,size,start=word(footer,10),long(footer,12),long(footer,16)
        check(long(footer,0) in (0x06054b50,0x05030207,0x05030208)
              and 0<count<=16384 and count==word(footer,8)
              and start+size==end and count*46<=size<=16*M)
        directory=header(start,size)
        self.entries={}
        p=total=0
        for _ in range(count):
            check(p+46<=size and long(directory,p) in (0x02014b50,0x05024b80))
            method=word(directory,p+10)
            crc,packed,raw,n,extra,note=struct.unpack_from('<IIIHHH',directory,p+16)
            total+=raw
            off=long(directory,p+42)
            local=header(off,30)
            s=off+30+word(local,26)+word(local,28)
            check(long(local,0) in (0x04034b50,0x85840000) and method in (0,8)
                  and method==word(local,8) and (method or packed==raw)
                  and not word(directory,p+8)&1 and s+packed<=start and total<=limit
                  and 0<n<=1024 and p+46+n<=size)
            path=directory[p+46:p+46+n].decode('utf-8','replace').replace(chr(92),'/')
            p+=46+n+extra+note
            if path.endswith('/') or any(a.startswith('.') or a=='__MACOSX' for a in path.split('/')):
                continue
            check(path not in self.entries,'压缩包内有同名文件')
            self.entries[path]=(s,packed,raw,method,crc)
        check(p==size)

    def get(self,name):
        check(name in self.entries,'缺少 '+name)
        pos,n,size,method,crc=self.entries[name]
        check(size<=64*M)
        data=self.data[pos:pos+n]
        if method:
            z=zlib.decompressobj(-15)
            data=z.decompress(data,size+1)
            check(z.eof)
        check(len(data)==size and zlib.crc32(data)==crc,'资源校验失败 '+name)
        return data

    def flat(self):
        check(all('/' not in n and '..' not in n and '\x00' not in n for n in self.entries))
        return {k:self.get(k) for k in self.entries}

def pack(files):
    check(len(files)<=4096 and sum(map(len,files.values()))<=128*M)
    out=io.BytesIO()
    with zipfile.ZipFile(out,'w',zipfile.ZIP_STORED) as z:
        for name in sorted(files):
            check(0<len(name.encode())<180 and '/' not in name and chr(92) not in name and '\x00' not in name)
            z.writestr(zipfile.ZipInfo(name), files[name])
    return out.getvalue()

def field(b,p,n=40):
    i=b.find(b'\0',p,p+n)
    check(i>=p)
    return bytes(b[p:i]).decode('utf8','replace')

class Mesh:
    def __init__(self,b):
        magic,v,nm,nn=struct.unpack_from('<IIII',b)
        check(magic==0x0107f060 and 0x5005<=v<=0x5007 and max(nm,nn)<=512,'不兼容的 ELU 模型')
        stride={0x5005:152,0x5006:584,0x5007:588}[v]
        self.mats=[]
        self.nodes=[]
        p=16
        for _ in range(nm):
            mat=bytearray(b[p:p+stride])
            check(len(mat)==stride)
            if stride==152:
                for j in (144,104):
                    mat[j:j]=bytes(216)
            if stride<588:
                mat+=bytes(4)
            self.mats.append(mat)
            p+=stride
        for _ in range(nn):
            start=p
            name=field(b,p)
            p+=256+long(b,p+252)*12
            p+=4+long(b,p)*104
            p+=4+long(b,p)*12
            mat=p-start
            p+=8+long(b,p+4)*244
            check(p<=len(b))
            self.nodes.append((name,bytearray(b[start:p]),mat))
        check(p==len(b))

    def apply(self,target,part):
        src,offset,mats=part
        node=bytearray(src)
        index=[entry[0] for entry in self.nodes].index(target)
        _,old,at=self.nodes[index]
        n=long(node,252)
        faces=long(node,256+12*n)
        check(0<n<=65535 and 0<faces<=65535 and long(node,offset+4)==n
              and field(node,40)==field(old,40),'骨架不匹配')
        check(0<len(mats)<=32 and long(mats[-1],4)==0xffffffff and long(mats[-1],60)==len(mats)-1)
        for i in range(faces):
            a=260+12*n+56*i
            check(max(struct.unpack_from('<III',node,a))<n and long(node,a+48)<32)
        bones={name:i for i,(name,_,_) in reversed(list(enumerate(self.nodes)))}
        for i in range(n):
            a=offset+8+i*244
            cnt=long(node,a+192)
            check(1<=cnt<=4)
            for k in range(cnt):
                bone=field(node,a+40*k)
                check(bone.startswith('Bip01') and bone in bones and long(node,a+160+4*k)&0x7f800000!=0x7f800000)
                put(node,a+176+k*4,bones[bone])
        mid=long(old,at)
        node[:40]=old[:40]
        put(node,offset,mid)
        self.nodes[index]=(target,node,offset)
        idx=[long(m,0) for m in self.mats].index(mid)
        self.mats=[m for m in self.mats if long(m,0)!=mid]
        for mat in reversed(mats):
            copy=bytearray(mat)
            put(copy,0,mid)
            self.mats.insert(idx,copy)

    def encode(self):
        return (struct.pack('<IIII',0x0107f060,0x5007,len(self.mats),len(self.nodes))
                +b''.join(self.mats)+b''.join(b for _,b,_ in self.nodes))

def outfit(root,path,original,prefix='skin_'):
    if not path:
        return None
    check(path.parent==root/'Skins' and path.resolve()==path.absolute())
    sources=list(path.rglob('*')) if path.is_dir() else [path]
    sources=[f for f in sources if regular(root,f) and not any(p.startswith('.') or p=='__MACOSX' for p in f.relative_to(root).parts)]
    check(len(sources)<=1024)
    files={}
    budget=96*M
    def accept(n):
        return n=='mesh.txt' or n.endswith(('.elu',)+TEXTURES)
    def add(n,b):
        nonlocal budget
        budget-=len(b)
        check(budget>=0 and len(files)<512 and n not in files,'皮肤包过大或有重名文件')
        files[n]=b
    bundles=[f for f in sources if f.suffix.lower() in ('.mrs','.zip')]
    check(len(bundles)<=1)
    if bundles:
        f=bundles[0]
        archive=Archive(bounded(root,f))
        if f.suffix.lower()=='.mrs':
            Mesh(archive.get('woman-parts01.elu'))
            archive.get('woman01.xml')
            return archive.flat()
        for name in archive.entries:
            n=name.split('/')[-1].lower()
            if accept(n):
                add(n,archive.get(name))
    for f in sources:
        if accept(f.name.lower()):
            add(f.name.lower(),bounded(root,f,32*M))
    if path.suffix.lower()=='.elu':
        for f in path.parent.iterdir():
            n=f.name.lower()
            if n=='mesh.txt' or n.endswith(TEXTURES):
                add(n,bounded(root,f,32*M))
    explicit=set(re.findall(r"""mesh_name\s*=\s*["'](eq_[a-z0-9_]+)["']""",files.get('mesh.txt',b'').decode('utf8','ignore').lower()))
    choices={}
    for n in sorted(files):
        if not n.endswith('.elu'):
            continue
        check(not n.startswith(('man-','man_')),'需要女角色骨架')
        model=Mesh(files[n])
        for name,node,at in model.nodes:
            tokens=name.lower().split('_')
            if len(tokens)<2 or tokens[0]!='eq' or (explicit and name.lower() not in explicit):
                continue
            slot='feet' if tokens[1]=='feets' else tokens[1]
            if slot in ('head','face','chest','hands','feet','legs'):
                choices.setdefault(slot,[]).append((name,node,at,[m for m in model.mats if long(m,0)==long(node,at)]))
    check(choices,'未找到兼容部件')
    def textures(option):
        _,node,at,materials=option
        mats=[bytearray(m) for m in materials]
        overlay={}
        for m in mats:
            for p in (64,320):
                base=field(m,p,256).replace(chr(92),'/').split('/')[-1].lower()
                if not base:
                    continue
                match=next((k for k in (base+'.dds',base,Path(base).stem+'.dds') if k in files),None)
                check(match and match.endswith(TEXTURES),'缺少贴图 '+base)
                img=files[match]
                check(len(img)>=18)
                if match.endswith('.dds'):
                    check(len(img)>=128 and img.startswith(b'DDS ') and 1<=long(img,12)<=8192 and 1<=long(img,16)<=8192)
                alias=prefix+base
                check(4<=len(alias.encode())<=128)
                m[p:p+256]=alias.encode().ljust(256,b'\0')
                overlay[alias+('.dds' if match.endswith('.dds') and not base.endswith('.dds') else '')]=img
        return (node,at,mats),overlay
    parts={}
    out=Archive(original(BASE)).flat()
    for slot,options in choices.items():
        prefer=[opt for opt in options if opt[0].lower().endswith('_'+path.stem.lower())]
        if len(prefer)==1 or len(options)==1:
            part,images=textures((prefer or options)[0])
        else:
            valid=[]
            for opt in options:
                try:
                    valid.append(textures(opt))
                except ValueError:
                    pass
            check(len(valid)==1,'请拆分套装或添加 Mesh.txt')
            part,images=valid[0]
        parts[slot]=part
        out.update(images)
    def apply(key,src,slots):
        mesh=Mesh(src)
        for slot,target in slots.items():
            if slot in parts:
                mesh.apply(target,parts[slot])
        out[key]=mesh.encode()
    key='woman-parts01.elu'
    apply(key,out[key],dict(feet='eq_feets_01',hands='eq_hands_01',head='eq_head_hair006',chest='eq_chest_01',legs='eq_legs_01',face='eq_face_003'))
    if 'head' in parts:
        key='woman-parts03.elu'
        apply(key,Archive(original('Model/woman_ogz.mrs')).get(key),{'head':'eq_head_pony'})
    if 'face' in parts:
        key='woman-parts02.elu'
        apply(key,out[key],{'face':'eq_face_001'})
    return out

def combined(original,player,bot):
    if not bot:
        return pack(player) if player else None
    out=dict(player) if player else Archive(original(BASE)).flat()
    out.update({k:v for k,v in bot.items() if k.startswith('target_')})
    out['practice.elu']=bot['woman-parts01.elu']
    check(b'woman-parts01.elu' in bot['woman01.xml'])
    out['practice.xml']=bot['woman01.xml'].replace(b'woman-parts01.elu',b'practice.elu',1)
    return pack(out)
