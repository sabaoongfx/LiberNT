import socket,json,sys,time
s=socket.socket(socket.AF_UNIX); s.connect('qmp.sock'); f=s.makefile('rw'); f.readline()
def c(x):
    f.write(json.dumps(x)+'\n'); f.flush()
    while 'return' not in (r:=json.loads(f.readline())) and 'error' not in r: pass
    if 'error' in r: print(r)
c({'execute':'qmp_capabilities'})
ev=lambda e:c({'execute':'input-send-event','arguments':{'events':e}})
at=None
def rel(dx,dy):
    for i in range(max(abs(dx),abs(dy))):
        e=[{'type':'rel','data':{'axis':a,'value':1 if d>0 else -1}} for a,d in (('x',dx),('y',dy)) if i<abs(d)]
        ev(e); time.sleep(.01)
a=sys.argv[1:]; i=0
while i<len(a):
    k=a[i]; i+=1
    if k=='m':
        x,y=int(a[i]),int(a[i+1]); i+=2
        n=8; x0,y0=at or (x-40,y-40)
        for j in range(1,n+1):
            ev([{'type':'abs','data':{'axis':q,'value':int((v0+(v-v0)*j/n)*32767/(z-1))}} for q,v,v0,z in (('x',x,x0,1280),('y',y,y0,800))]); time.sleep(.03)
        at=(x,y)
    elif k=='w':
        n=int(a[i]); i+=1
        for _ in range(abs(n)):
            for d in (True,False): ev([{'type':'btn','data':{'button':'wheel-down' if n>0 else 'wheel-up','down':d}}])
            time.sleep(.12)
    elif k=='r':
        for d in (True,False): ev([{'type':'btn','data':{'button':'right','down':d}}]); time.sleep(.1)
    elif k in 'du': ev([{'type':'btn','data':{'button':'left','down':k=='d'}}]); time.sleep(.1)
    elif k=='t': time.sleep(float(a[i])); i+=1
    elif k=='s':
        c({'execute':'screendump','arguments':{'filename':'/tmp/act.ppm'}})
        import shutil; shutil.copyfile('/tmp/act.ppm','/mnt/c/Users/Alex/AppData/Local/Temp/%s.ppm'%a[i]); i+=1
