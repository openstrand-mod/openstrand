"""Death Stranding PC save (de/en)cryption and user-id rewrite.
Port of the format logic in mi5hmash/DeathStrandingSaveDataResigner (MIT), read and verified 2026-11-08.
XOR stream: key = MurmurHash3_x64_128 body+fmix over (data[4:8] + key material[4:16]), seed 0x2A.
Usage: dsresign.py info FILE | dsresign.py resign IN OUT USER_ID | dsresign.py check FILE.. (tail_report: will the game take it)
     | dsresign.py repair BASELINE_DIR [--originals DIR] [--out DIR] (repaired copies in BASELINE_DIR.repaired, nothing else written)"""
import struct, sys
M=(1<<64)-1
KM=bytes([0x46,0x3F,0xBB,0xBC,0x7B,0x6F,0x57,0xED,0x9B,0x41,0x7D,0x36,0xE3,0x26,0x12,0xBC])
MAGIC=0xC0391E1D
def rotl(x,r): return ((x<<r)|(x>>(64-r)))&M
def fmix(k):
    k^=k>>33; k=(k*0xFF51AFD7ED558CCD)&M; k^=k>>33; k=(k*0xC4CEB9FE1A85EC53)&M; k^=k>>33; return k
def key_for(hdr4):
    k0,k1=struct.unpack('<QQ',bytes(hdr4)+KM[4:]); s=0x2A; c1=0x87C37B91114253D5; c2=0x4CF5AD432745937F
    k0=(k0*c1)&M; k0=rotl(k0,31); k0=(k0*c2)&M; k0^=s; k0=rotl(k0,27); k0=(k0+s)&M; k0=(k0*5+0x52DCE729)&M
    k1=(k1*c2)&M; k1=rotl(k1,33); k1=(k1*c1)&M; k1^=s; k1=rotl(k1,31); k1=(k1+k0)&M; k1=(k1*5+0x38495AB5)&M
    k0^=16; k1^=16  # span length 2 ulongs * 8
    k0=(k0+k1)&M; k1=(k1+k0)&M; k0=fmix(k0); k1=fmix(k1); k0=(k0+k1)&M; k1=(k1+k0)&M
    return struct.pack('<QQ',k0,k1)
def xor(data):
    """In place on bytearray `data` (the raw block starting at the magic); toggles encryption. The 16-byte key repeats
    over the whole body, the last n%8 bytes included (they continue at key[(n-n%8)%16])."""
    key=key_for(data[4:8]); body=memoryview(data)[8:]; n=len(body)
    if n: body[:]=(int.from_bytes(body,'little')^int.from_bytes((key*(n//16+1))[:n],'little')).to_bytes(n,'little')
def xor_before_fix(data):
    """xor() as it was until 2026-11-24: the last n%8 bytes always took key[0..], wrong whenever the 8-byte words before
    them end half-way through the key ((n-n%8)%16 == 8). Kept to say what a file re-signed by it looks like (tests)."""
    xor(data); mask=tail_mask(data[4:8],len(data)-8)
    for i,m in enumerate(mask): data[len(data)-len(mask)+i]^=m
def tail_mask(hdr4,n,tail=None):
    """What the old xor() got wrong on a body of N bytes: one XOR byte for each of its last n%8 bytes (key[i]^key[8+i];
    nothing when the words before end on a whole key). TAIL: that many last bytes whatever N (an unknown older length)."""
    key=key_for(hdr4); t=n%8 if tail is None else tail
    return bytes(key[i]^key[8+i] for i in range(t)) if tail is not None or (n-n%8)%16==8 else b''
def split(raw):
    if struct.unpack_from('<I',raw,0)[0]==MAGIC: return None,bytearray(raw)
    sz=[int(raw[i:i+8].split(b'\0')[0]) for i in (0,8,16)]
    off=24+sz[0]+sz[1]
    if struct.unpack_from('<I',raw,off)[0]!=MAGIC: raise ValueError('missing magic')
    return (bytes(raw[24:off]),sz,bytes(raw[:24])),bytearray(raw[off:])
def join(head,data):
    """HEAD from split() (or (meta+png, sizes)) and the block. A size field whose number did not change keeps the
    file's own 8 bytes: the game leaves stray bytes after the digits' NUL, and a re-sign back gives the first file."""
    if head is None: return bytes(data)
    pre,sz=head[:2]; was=head[2] if len(head)>2 else b''; meta=pre[:sz[0]]; png=pre[sz[0]:]
    h=b''.join(was[8*i:8*i+8] if was and sz[i]==v else str(v).encode().ljust(8,b'\0') for i,v in enumerate((len(meta),len(png),len(data))))
    return h+meta+png+bytes(data)
def user_id(plain):
    n=struct.unpack_from('<I',plain,8)[0]; assert n<=255; return plain[12:12+n].decode('ascii')
def set_user_id(plain,uid):
    n=struct.unpack_from('<I',plain,8)[0]; assert n<=255
    return plain[:8]+struct.pack('<I',len(uid))+uid.encode('ascii')+plain[12+n:]
PERIOD=6   # every save body seen ends in a repeating 6-byte record (39 game-written and 64 community checkpoints)
def tail_damage(plain):
    """The correctly decrypted block PLAIN against the 6-byte period its body ends in: None when the 48 bytes before the
    last 12 do not show the period (unknown layout), else (misaligned, old_tail, garbage). At most 7 bytes can be
    damaged by a re-sign. misaligned: the last n%8 bytes carry the old xor()'s wrong key half (this file was written by
    it). old_tail: that many last bytes carry the same mistake from an EARLIER length (the original was decrypted by the
    old xor(), then the user id's length moved the body: the bytes went back in still wrong); None when the rest of the
    damage is not that (GARBAGE bytes from the first wrong one, nothing this tool did)."""
    end=len(plain); n=end-8
    if end<80 or any(plain[k]!=plain[k-PERIOD] for k in range(end-54,end-12)): return None
    want=bytes(plain[end-18+(k-end+18)%PERIOD] for k in range(end-12,end)); best=None
    for own in (b'',tail_mask(plain[4:8],n)) if tail_mask(plain[4:8],n) else (b'',):
        got=bytearray(plain[end-12:]);
        for i,m in enumerate(own): got[12-len(own)+i]^=m
        wrong=[k for k in range(12) if got[k]!=want[k]]; garbage=12-wrong[0] if wrong else 0
        old=next((t for t in range(8) if garbage<=t and bytes(g^m for g,m in zip(got[12-t:],tail_mask(plain[4:8],0,t)))==want[12-t:]),None) if garbage else 0
        cand=(bool(own),old,garbage)
        if best is None or (cand[1] is not None,-cand[2])>(best[1] is not None,-best[2]): best=cand
    return best
def tail_report(raw):
    """Whether a checkpoint's last bytes are whole (game-free, 2026-11-24): will the game take it, or say 'Save data is
    corrupted, and cannot be loaded.' Until that day xor() wrote and read the trailing n%8 bytes with the wrong half of
    the key when (n-n%8)%16 == 8 (xor_before_fix). A file re-signed by it is damaged two ways: `garbage` (the ORIGINAL's
    tail read wrongly, moved by the new user id's length, written back as it was: the plaintext no longer ends in the
    6-byte period) and `misaligned` (this file's own tail written with the wrong half). The game-written ep1 checkpoints
    (39) all end in the period under xor() and 17 of them do not under the old one; of the 100% set's 64, re-signed from
    an id 14 longer, 37 were damaged (19 both ways, 10 misaligned, 8 garbage). Live: the 5 that load (manualsave0,
    autosave6, quicksave0/21/22) have neither; the 2 the game refused (manualsave17 f1, quicksave12 sl5/sl3) have
    garbage. `repairable`: the damage is exactly the old xor()'s (repair() below undoes it; not live verified)."""
    head,data=split(raw); plain=bytearray(data); xor(plain); n=len(plain)-8; d=tail_damage(plain)
    if d is None: return dict(size=len(raw),tail_bytes=n%8,garbage=None,misaligned=False,loadable=False,repairable=False,
                              why='its body does not end in the usual 6-byte period (unknown layout)')
    misaligned,old,garbage=d; whole=not garbage and not misaligned
    return dict(size=len(raw),tail_bytes=n%8,garbage=garbage,misaligned=misaligned,loadable=whole,repairable=not whole and old is not None,
                why=None if whole else f'{garbage} trailing byte(s) damaged by the re-sign' if garbage and old is not None else
                    f'{garbage} trailing byte(s) damaged (not by the re-sign)' if garbage else 'its trailing bytes were encrypted with the wrong half of the key')
def resign(raw,uid):
    """RAW (a checkpoint or profile file as the game wrote it) for another user id."""
    head,data=split(raw); xor(data); data=bytearray(set_user_id(data,uid)); xor(data); return join(head,data)
def repair(raw,original=None):
    """A checkpoint damaged by the old re-sign, rebuilt: (new file bytes or None, what was done). With ORIGINAL (the
    file the damaged one was re-signed from, whole) it is that file re-signed for RAW's user id; without, the old
    xor()'s two mistakes are undone in RAW itself, and taken only when the body then ends in its period again. With
    both, the two must agree byte for byte."""
    head,data=split(raw); plain=bytearray(data); xor(plain); report=tail_report(raw); own=None; uid=user_id(plain)
    if report['loadable']: return None,dict(report,action='whole: nothing to do')
    d=tail_damage(plain)
    if d and d[1] is not None:
        misaligned,old,_=d; end=len(plain)
        for mask in (tail_mask(plain[4:8],end-8) if misaligned else b'', tail_mask(plain[4:8],0,old)):
            for i,m in enumerate(mask): plain[end-len(mask)+i]^=m
        xor(plain); own=join(head,plain)
        if not tail_report(own)['loadable']: own=None
    if original is not None:
        was=tail_report(original)
        if not was['loadable']: return None,dict(report,action=f"not repaired: the original is not whole ({was['why']})")
        built=join(head,split(resign(original,uid))[1])   # under this file's own plain header (its dates)
        if not tail_report(built)['loadable']: return None,dict(report,action='not repaired: the original re-signed is not whole')
        if own is not None and own!=built: return None,dict(report,action='not repaired: the original re-signed and the tail repair disagree')
        return built,dict(report,action='rebuilt from the original'+(' (the tail repair gives the same bytes)' if own else ''),changed=_changed(raw,built))
    if own is None: return None,dict(report,action='not repaired: '+report['why']+', and no original')
    return own,dict(report,action='tail repaired in a copy (no original here)',changed=_changed(raw,own))
def _changed(a,b):
    return dict(size=(len(a),len(b)),offsets=[i for i in range(min(len(a),len(b))) if a[i]!=b[i]][:16]) if len(a)!=len(b) else dict(offsets=[i for i in range(len(a)) if a[i]!=b[i]])
def repair_set(baseline,out=None,originals=None,log=print):
    """Every <save>/checkpoint.dat of the folder BASELINE into OUT (default BASELINE.repaired, which must not exist):
    whole files copied as they are, damaged ones repaired (from ORIGINALS/<save>/checkpoint.dat when that exists),
    files that cannot be repaired left out. Nothing under BASELINE or ORIGINALS is written. REPAIR.json in OUT says per
    file what changed; swapping the folders is the caller's step. Returns that record."""
    import hashlib, json, os, shutil
    def read(path):
        with open(path,'rb') as f: return f.read()
    baseline=os.path.abspath(baseline); out=out or baseline+'.repaired'
    if os.path.exists(out): raise SystemExit(f'{out} exists: remove it or name another --out')
    os.makedirs(out); files={}; sha=lambda b: hashlib.sha256(b).hexdigest()
    for name in sorted(os.listdir(baseline)):
        src=f'{baseline}/{name}'; f=f'{src}/checkpoint.dat'
        if not os.path.isfile(f):
            if os.path.isfile(src): shutil.copyfile(src,f'{out}/{name}')
            continue
        raw=read(f); o=f'{originals}/{name}/checkpoint.dat' if originals else None
        new,did=repair(raw,read(o) if o and os.path.isfile(o) else None)
        keep=raw if did['loadable'] else new; did.update(sha256_before=sha(raw),sha256_after=sha(keep) if keep else None); files[name]=did
        if keep is not None:
            os.makedirs(f'{out}/{name}')
            with open(f'{out}/{name}/checkpoint.dat','wb') as w: w.write(keep)
        if not did['loadable']: log(f"{name}: {did['why']}{' + its own tail misaligned' if did['misaligned'] and did['garbage'] else ''}: {did['action']}"+(f", bytes changed at {did['changed']['offsets']} of {did['size']}" if new else ''))
    count=lambda k: sum(1 for d in files.values() if k(d))
    record=dict(baseline=baseline,out=out,originals=originals,files=files,whole=count(lambda d: d['loadable']),
                repaired=count(lambda d: not d['loadable'] and d['sha256_after']),not_repaired=count(lambda d: not d['loadable'] and not d['sha256_after']))
    with open(f'{out}/REPAIR.json','w') as w: json.dump(record,w,indent=1)
    log(f"{baseline}: {len(files)} checkpoint(s), {record['whole']} whole, {record['repaired']} repaired into {out}, {record['not_repaired']} not repaired")
    return record
if __name__=='__main__':
    if sys.argv[1]=='check':   # check FILE..: which checkpoints the game will take
        for f in sys.argv[2:]:
            with open(f,'rb') as r: print(f,tail_report(r.read()))
        sys.exit(0)
    if sys.argv[1]=='repair':  # repair BASELINE_DIR [--originals DIR] [--out DIR]: repaired copies in a NEW folder
        opt=dict(zip(sys.argv[3::2],sys.argv[4::2])); r=repair_set(sys.argv[2],opt.get('--out'),opt.get('--originals'))
        sys.exit(1 if r['not_repaired'] else 0)
    cmd=sys.argv[1]
    with open(sys.argv[2],'rb') as r: raw=r.read()
    head,data=split(raw); xor(data)
    if cmd=='info': print(sys.argv[2],'checkpoint' if head else 'profile',len(raw),'user',user_id(data))
    elif cmd=='resign':
        was=tail_report(raw) if head else None; new=resign(raw,sys.argv[4])
        with open(sys.argv[3],'wb') as w: w.write(new)
        if was and not was['loadable']: print(f"warning: {sys.argv[2]} is damaged ({was['why']}) and so is the re-signed copy: dsresign.py repair",file=sys.stderr)
