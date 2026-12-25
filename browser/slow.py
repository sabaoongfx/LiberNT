import http.server,time,socketserver
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(s):
        n=s.path.strip('/')
        if n=='c':
            b=open('/tmp/con.html','rb').read();s.send_response(200);s.send_header('Content-Type','text/html');s.end_headers();s.wfile.write(b);return
        if n=='nothing.js': s.send_error(404);return
        size=6_000_000; blk=b'LiberNT download\n'*3855
        if n in('','index.html'):
            b=b'<h1>Downloads</h1><p><a href="/report.zip">report.zip</a><p><a href="/stream.bin">stream.bin</a><p><a href="/cut.zip">cut.zip</a><p><a href="/notes.zip">notes.zip</a>'
            s.send_response(200);s.send_header('Content-Type','text/html');s.send_header('Content-Length',str(len(b)));s.end_headers();s.wfile.write(b);return
        s.send_response(200);s.send_header('Content-Type','application/octet-stream')
        small=n.startswith('notes')
        if small: size=len(blk)
        if n!='stream.bin': s.send_header('Content-Length',str(size))
        s.end_headers(); sent=0
        while sent<size:
            c=blk[:size-sent]
            try: s.wfile.write(c)
            except OSError: print('closed',n,sent,flush=True);return
            sent+=len(c)
            if n=='cut.zip' and sent>500000: return
            if not small: time.sleep(.25)
        print('full',n,sent,flush=True)
class S(socketserver.ThreadingMixIn,http.server.HTTPServer): daemon_threads=True
S(('127.0.0.1',8124),H).serve_forever()
