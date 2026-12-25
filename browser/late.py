import http.server,time
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s,*a): pass
    def do_GET(s):
        if s.path=='/late': time.sleep(5)
        b=b'<!DOCTYPE html><title>Page %s</title><p>Page %s</p><p><a href="/late">late page</a></p>'%(s.path.encode(),s.path.encode()); s.send_response(200); s.send_header('Content-Type','text/html'); s.send_header('Content-Length',str(len(b))); s.end_headers(); s.wfile.write(b)
http.server.ThreadingHTTPServer(('127.0.0.1',8127),H).serve_forever()
