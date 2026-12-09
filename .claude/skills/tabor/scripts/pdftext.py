import sys,re,zlib
data=open(sys.argv[1],'rb').read(); out=open(sys.argv[2],'w',encoding='utf-8')
tok=re.compile(rb'\(((?:\\.|[^\\)])*)\)|(Td|TD|T\*|Tm|ET)\b|(\')',re.S)
n=0
for m in re.finditer(rb'stream\r?\n',data):
    s=m.end(); e=data.find(b'endstream',s)
    try: d=zlib.decompress(data[s:e])
    except Exception: continue
    if b'BT' not in d: continue
    n+=1; buf=[]
    for t in tok.finditer(d):
        if t.group(1) is not None:
            x=re.sub(rb'\\(.)',rb'\1',t.group(1)); buf.append(x.decode('cp1250','replace'))
        else: buf.append('\n' if t.group(2) in (b'Tm',b'ET',b'T*') or t.group(3) else ' ')
    txt=re.sub(r'[ \t]+',' ',''.join(buf)); txt=re.sub(r'\n\s*\n+','\n',txt)
    out.write('\n##### stream %d\n'%n+txt)
print(n)
