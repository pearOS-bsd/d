import re,sys,plistlib
sys.path.insert(0,'.')
def recs(fn):
    out=[]
    for blk in open(fn).read().split('\n== ')[1:]:
        lines=blk.split('\n');h=lines[0].split()
        d=h[0]
        if d=='CREATE_MACH_SERVICE':continue
        kv={}
        for l in lines[2:]:
            m=re.match(r'\s+(\S+) = (\S+)(?: |$)(.*)',l)
            if m:kv[m.group(1)]=(m.group(2),m.group(3))
        out.append((d,kv))
    return out
def norm(d,kv):
    s=[d]
    for k in sorted(kv):
        t,v=kv[k]
        if k=='MRXPC_NOWPLAYING_PLAYER_PATH_DATA_KEY':
            try:b=bytes.fromhex(v.strip().split()[0]) if v.strip() else b""
            except ValueError:b=b"GARBLED"
            v='len%d'%len(b)
            # volatile: pid, bundle fallback
        elif t.startswith('data'):
            try:b=bytes.fromhex(v.strip().split()[0]) if v.strip() else b""
            except ValueError:b=b"GARBLED"
            if b[:6]==b'bplist':
                try:
                    p=plistlib.loads(b)
                    def vol(x):
                        if isinstance(x,dict):return {a:vol(b2) for a,b2 in x.items() if 'Timestamp' not in a and a!='kMRMediaRemoteOptionCommandID' and a!='kMRMediaRemoteOptionSenderID'}
                        if isinstance(x,bytes):return 'bytes%d'%len(x)
                        return x
                    v=repr(sorted(vol(p).items()))
                except Exception:v='bplist%d'%len(b)
            else:v='len%d'%len(b)
        elif k in('MRXPC_TIMESTAMP',):v='-'
        vv=re.sub(r'bytes\d+|len\d+','N',v);tt=re.sub(r'\(\d+\)','',t);s.append(f'{k}={tt}:{vv}')
    return ' | '.join(s)
for a,b in [('pub.log','pub2.log'),('cl.log','cl2.log')]:
    A=[norm(*r) for r in recs(a)];B=[norm(*r) for r in recs(b)]
    # order-insensitive within process: compare multisets, also report order differences
    from collections import Counter
    ca,cb=Counter(A),Counter(B)
    print(f'== {a} (Apple, {len(A)}) vs {b} (ours, {len(B)}): only Apple {sum((ca-cb).values())}, only ours {sum((cb-ca).values())}, same order {A==B}')
    for x in (ca-cb):print(' APPLE-ONLY',x[:400])
    for x in (cb-ca):print(' OURS-ONLY ',x[:400])
