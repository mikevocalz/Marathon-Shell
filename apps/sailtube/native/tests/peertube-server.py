"""An HTTPS server that answers as framatube.org and sepiasearch.org do, with
the shapes in tests/peertube-fixtures.cjs and the media from make-media.sh."""
import http.server, json, ssl, sys
from pathlib import Path

media, certificate, port = Path(sys.argv[1]), sys.argv[2], int(sys.argv[3])
SITE = "https://framatube.org"
UUID = "9122bffc-9a51-428d-a3f3-d7e81d30faba"
CHANNEL = {"name": "lextracteur", "displayName": "L’Extracteur", "host": "framatube.org"}


def video(uuid, name, seconds):
    return {"uuid": uuid, "name": name, "url": f"{SITE}/videos/watch/{uuid}", "duration": seconds,
            "isLive": False, "thumbnailPath": "/media/thumb.jpg", "channel": CHANNEL}


FEED = [video(UUID, "Listed video", 6)] + [
    video(UUID.replace("9122", f"{n:04}"), f"Another video with a longer title, number {n}", 61 * n) for n in range(1, 9)]
DETAIL = {**FEED[0], "files": [], "streamingPlaylists": [{"type": 1, "playlistUrl": f"{SITE}/media/hls/360.m3u8", "files": [
    {"height": h, "resolution": {"id": h}, "hasAudio": True, "hasVideo": True, "fileUrl": f"{SITE}/media/clip.mp4",
     "playlistUrl": f"{SITE}/media/hls/360.m3u8"} for h in (720, 360, 240)]}]}
ANSWERS = [
    (f"/api/v1/videos/{UUID}/captions", {"data": [{"language": {"id": "fr", "label": "French"}, "captionPath": "/media/fr.vtt"}]}),
    (f"/api/v1/videos/{UUID}", DETAIL),
    ("/api/v1/videos?", {"data": FEED}),
    ("/api/v1/search/videos?search=spring", {"data": [video("3d95fb3d-c866-42c8-9db1-fe82f48ccb95", "Spring - Blender Open Movie", 464)]}),
]


class Handler(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
        for path, answer in ANSWERS:
            if self.path.startswith(path):
                body = json.dumps(answer).encode()
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
        if not self.path.startswith("/media/"):
            self.send_error(404)
            return
        self.path = self.path.removeprefix("/media")
        super().do_GET()


server = http.server.ThreadingHTTPServer(("127.0.0.1", port), lambda *a: Handler(*a, directory=str(media)))
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain(certificate)
server.socket = context.wrap_socket(server.socket, server_side=True)
server.serve_forever()
