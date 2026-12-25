import http.server,threading,time,socket,json,itertools,statistics,os
hit={}
def page(kind,n,color):
    h=' onclick="x()"' if kind=='inline' else ''
    s='<script>var z=1</script>' if kind=='script' else ''
    return ('<!DOCTYPE html><title>t</title><style>body{background:%s}</style>%s<p%s>first</p>'%(color,s,h)+'<p>Some <b>text</b> with <a href="/x">a link</a> in it.</p>\n'*n).encode()
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s,*a): pass
    def do_GET(s):
        p=s.path.strip('/').split('-')
        if len(p)<4: s.send_error(404); return
        hit[s.path]=time.time(); b=page(p[0],int(p[1]),'#'+p[2]); s.send_response(200); s.send_header('Content-Type','text/html'); s.send_header('Content-Length',str(len(b))); s.end_headers(); s.wfile.write(b)
srv=http.server.ThreadingHTTPServer(('127.0.0.1',8126),H); threading.Thread(target=srv.serve_forever,daemon=True).start()
q=socket.socket(socket.AF_UNIX); q.connect('qmp.sock'); f=q.makefile('rw'); f.readline()
def c(x):
    f.write(json.dumps(x)+'\n'); f.flush()
    while 'return' not in (r:=json.loads(f.readline())) and 'error' not in r: pass
c({'execute':'qmp_capabilities'})
K={':':'shift+semicolon','/':'slash','.':'dot','-':'minus'}
def key(k): c({'execute':'send-key','arguments':{'keys':[{'type':'qcode','data':z} for z in k.split('+')],'hold-time':20}}); time.sleep(.05)
def pixel():
    c({'execute':'screendump','arguments':{'filename':'/tmp/tm.ppm'}})
    d=open('/tmp/tm.ppm','rb').read(); h=d.split(b'\n',3); w=int(h[1].split()[0]); o=len(d)-len(h[3])+(500*w+900)*3; return tuple(d[o:o+3])
cols=itertools.cycle([('0f0',(0,255,0)),('f0f',(255,0,255)),('0ff',(0,255,255))]); R={}; i=0
end=time.time()+100
for rnd in range(4):
    for n in (5,1500):
        for kind in ('plain','inline','script'):
            if time.time()>end: break
            i+=1; name,want=next(cols); u='/%s-%d-%s-%d'%(kind,n,name,i)
            key('ctrl+l'); [key(K.get(ch,ch)) for ch in 'http://10.0.2.2:8126'+u]; key('ret'); t=time.time()
            while time.time()-t<12:
                if u in hit and pixel()==want: R.setdefault((n,kind),[]).append(time.time()-hit[u]); break
                time.sleep(.01)
            else: print('no answer',u,u in hit,pixel())
            time.sleep(.3)
for k,v in sorted(R.items()): print(k,'median %.0f ms'%(1000*statistics.median(v)),[round(1000*x) for x in v])
