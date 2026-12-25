import socket,json,time,re,sys,collections
label=sys.argv[1]
for _ in range(90):
    try:
        if b'APPLAUNCH_DONE' in open('live.log','rb').read(): break
    except OSError: pass
    time.sleep(1)
time.sleep(4)
q=socket.socket(socket.AF_UNIX); q.connect('qmp.sock'); f=q.makefile('rw'); f.readline()
def c(x):
    f.write(json.dumps(x)+'\n'); f.flush()
    while 'return' not in (r:=json.loads(f.readline())) and 'error' not in r: pass
c({'execute':'qmp_capabilities'})
K={':':'shift+semicolon','/':'slash','.':'dot','-':'minus','_':'shift+minus'}
def key(k): c({'execute':'send-key','arguments':{'keys':[{'type':'qcode','data':z} for z in k.split('+')],'hold-time':20}}); time.sleep(.05)
for n,u in enumerate(('duckduckgo.com',)):
    key('ctrl+l'); [key(K.get(ch,ch)) for ch in u]; at=len(open('live.log','rb').read()); key('ret'); t=time.time(); last=at; quiet=time.time()
    while time.time()-t<40 and (time.time()-quiet<6 or time.time()-t<30):
        time.sleep(.5); m=len(open('live.log','rb').read())
        if m!=last and b'LAP' in open('live.log','rb').read()[last:]: quiet=time.time()
        last=m
    c({'execute':'screendump','arguments':{'filename':'h%d.ppm'%n}})
    D=collections.OrderedDict(); ev=[]
    for l in open('live.log','rb').read()[at:].decode('latin1').splitlines():
        m=re.search(r'LAP (\d+) (\d+) (\d+) (\S+) (\d+)',l)
        if m: a=D.setdefault(m[4],[]); a.append(int(m[5])); ev.append((int(m[1]),int(m[3]),m[4],int(m[5])))
    print('==',label,u,'busy span %.1f s'%((ev[-1][0]-ev[0][0]+ev[0][3])/1000 if ev else 0))
    for k,v in sorted(D.items(),key=lambda x:-sum(x[1]))[:16]: print('   %-20s %3d x  total %6d ms  longest %5d ms'%(k,len(v),sum(v),max(v)))

for e in ev: print('  %7.2f %s%s %d'%((e[0]-e[3])/1000,'  '*e[1],e[2],e[3]))
