import sys
def rv(b,i):
    r=0;s=0
    while True:
        c=b[i];i+=1;r|=(c&0x7f)<<s;s+=7
        if c<0x80:break
    return r,i
def dec(b,ind=0,depth=0):
    i=0;out=[]
    while i<len(b):
        try:
            k,i=rv(b,i);f,w=k>>3,k&7
            if w==0:v,i=rv(b,i);out.append("  "*ind+f"{f}: varint {v}")
            elif w==1:out.append("  "*ind+f"{f}: f64 {b[i:i+8].hex()}");i+=8
            elif w==5:out.append("  "*ind+f"{f}: f32 {b[i:i+4].hex()}");i+=4
            elif w==2:
                l,i=rv(b,i);p=b[i:i+l];i+=l
                try:
                    s=p.decode('utf8')
                    if s.isprintable() and l>0:out.append("  "*ind+f'{f}: str "{s}"');continue
                except:pass
                sub=None
                if depth<6 and l>0:
                    try:sub=dec(p,ind+1,depth+1)
                    except Exception:sub=None
                if sub:out.append("  "*ind+f"{f}: msg");out+=sub
                else:out.append("  "*ind+f"{f}: bytes {p.hex()}")
            else:raise ValueError
        except Exception as e:
            raise
    return out
for a in sys.argv[1:]:
    print(a);print("\n".join(dec(bytes.fromhex(a))))
