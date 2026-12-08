"""Static: dump reflected classes of the pinned ds.exe by name prefix: members, offsets, types, JSON keys.
Usage: otgc.py [PREFIX] > schema.json"""
import pe,struct,re,json,sys
d=pe.d;B=pe.B
prefix=(sys.argv[1] if len(sys.argv)>1 else 'OTGC').encode()
def ptr(v):return bool(v) and B<=v<B+0x8000000 and pe.off(v-B) is not None
def s(v,n=80):
    if not ptr(v):return None
    t=pe.cstr(v-B,n)
    return t if t and all(32<=ord(c)<127 for c in t) else None
def typename(tp,depth=0):
    if not ptr(tp) or depth>3:return '?'
    r=tp-B;h=pe.q(r)
    if h&0xffffffff!=0xffffffff:return 'type@%x'%r
    kind=(h>>32)&0xff
    if kind==4:return s(pe.q(r+0x40)) or 'class@%x'%r
    n=s(pe.q(r+0x10))
    if n:return n                                   # atom / enum
    # container or pointer: item type at +8, container info at +0x10 (its name at +0)
    item=pe.q(r+8);info=pe.q(r+0x10);cn=s(pe.q(info-B)) if ptr(info) else None
    return '%s<%s>'%(cn or 'kind%d'%kind,typename(item,depth+1))
classes={}
for m in re.finditer(rb'\0('+prefix+rb'[A-Za-z0-9_]*)\0',d):
    r=pe.rva(m.start()+1)
    if r is None:continue
    p=struct.pack('<Q',B+r);i=0
    while True:
        i=d.find(p,i)
        if i<0:break
        rr=pe.rva(i);i+=1
        if rr is None:continue
        h=pe.q(rr-0x40)
        if h is None or h&0xffffffff!=0xffffffff or (h>>32)&0xff!=4:continue
        desc=rr-0x40;count=(h>>56)&0xff;nbases=(h>>48)&0xff;size=pe.q(desc+0x10)>>32
        bases=[];bt=pe.q(desc+0x60)
        for k in range(nbases):
            if ptr(bt):bases.append(typename(pe.q(bt-B+16*k)))
        mt=pe.q(desc+0x68);members=[]
        for k in range(count):
            if not ptr(mt):break
            a=mt-B+0x38*k;tp,off,np=pe.q(a),pe.q(a+8),pe.q(a+16)
            members.append({'name':s(np),'offset':off&0xffff,'flags':off>>16,'type':typename(tp)})
        classes[m.group(1).decode()]={'descriptor':hex(desc),'size':size,'bases':bases,'members':members,'_name_rva':r}
# JSON key tables: {member name, key, 4 zero qwords} runs, found through the block that names the class first
for nm,c in classes.items():
    p=struct.pack('<Q',B+c.pop('_name_rva'));i=0;keys={}
    while True:
        i=d.find(p,i)
        if i<0:break
        rr=pe.rva(i);i+=1
        if rr is None or rr==int(c['descriptor'],16)+0x40:continue
        jt=pe.q(rr+8)
        if not ptr(jt):continue
        k=jt-B
        for _ in range(len(c['members'])+4):
            a,b=s(pe.q(k)),s(pe.q(k+8))
            if not a or not b or any(pe.q(k+16+8*z) for z in range(4)):break
            keys[a]=b;k+=0x30
    for m in c['members']:m['json']=keys.get(m['name'])
json.dump(classes,sys.stdout,indent=1)
