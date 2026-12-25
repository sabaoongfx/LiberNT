import socket,json,sys,time
s=socket.socket(socket.AF_UNIX); s.connect('qmp.sock'); f=s.makefile('rw'); f.readline()
def c(x):
    f.write(json.dumps(x)+'\n'); f.flush()
    while True:
        r=json.loads(f.readline())
        if 'return' in r or 'error' in r: return r
c({'execute':'qmp_capabilities'})
for k in sys.argv[1:]:
    r=c({'execute':'send-key','arguments':{'keys':[{'type':'qcode','data':q} for q in k.split('+')]}}); time.sleep(.2)
    if 'error' in r: print(r)
