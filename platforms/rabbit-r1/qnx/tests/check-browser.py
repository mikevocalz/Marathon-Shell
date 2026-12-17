"""Use a loopback HTTP origin to exercise the real shell browser without Wi-Fi."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import os, subprocess, sys, threading

class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/favicon.ico":
            self.send_response(204)
            self.end_headers()
            return
        if self.path == "/page.js":
            js = b"""window.showPage = () => {
                const results = document.createElement('main')
                for (let i = 1; i <= 64; i++) {
                    const row = document.createElement('p')
                    row.textContent = '#' + i + '   Runner ' + (100 + i)
                    results.appendChild(row)
                }
                document.body.appendChild(results)
                document.title = 'R1 ' + window.pageName
                document.getElementById('result').textContent = 'JavaScript calculated 7 + 2 = ' + (7 + 2)
            }"""
            self.send_response(200)
            self.send_header("Content-Type","text/javascript")
            self.send_header("Content-Length",str(len(js)))
            self.end_headers()
            self.wfile.write(js)
            return
        if self.path not in ("/","/second","/start"):
            self.send_error(404)
            return
        if self.path == "/start":
            self.send_response(302)
            self.send_header("Location", "/")
            self.end_headers()
            return
        name = "first" if self.path == "/" else "second"
        html = f"""<!doctype html><html><head><title>Waiting for JavaScript</title>
        <meta name="viewport" content="width=device-width, initial-scale=1"></head>
        <body><h1>Marathon on the R1</h1><p>This is the {name} page.</p>
        <p id="result">Script unavailable</p>
        <script>window.pageName="{name}"</script>
        <script src="/page.js"></script>
        <script>document.addEventListener('DOMContentLoaded', () => Promise.resolve().then(showPage))</script>
        <p><a href="/second">Next page</a></p></body></html>""".encode()
        self.send_response(200)
        self.send_header("Content-Type","text/html; charset=utf-8")
        self.send_header("Content-Length",str(len(html)))
        self.end_headers()
        self.wfile.write(html)

with ThreadingHTTPServer(("127.0.0.1",0),Site) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
               R1_BROWSER_FIXTURE=f"http://127.0.0.1:{server.server_port}/")
    run = subprocess.run([str(Path(sys.argv[1]).resolve()),"--self-test",*sys.argv[2:]],
                         env=env,timeout=25)
    server.shutdown()
    sys.exit(run.returncode)
