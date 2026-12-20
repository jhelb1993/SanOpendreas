"""Loopback HTTP(S) radio fixture for mp_visibility.pwn. Requires ffmpeg, lame and Python 3."""
import io, wave, sys, ssl, os, tempfile, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import subprocess

# Synthesise a repeating arpeggio. Keep it in memory and serve only the test routes.
source = ("aevalsrc=0.27*sin(2*PI*220*t)+0.20*sin(2*PI*330*t)"
          "+0.28*sin(2*PI*(440+110*mod(floor(t*4)\\,4))*t)*exp(-5*mod(t\\,0.25))"
          ":s=44100:d=24")
pcm = subprocess.check_output(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", source,
                                "-ac", "2", "-f", "s16le", "pipe:1"])
clip = subprocess.check_output(["lame", "--silent", "-r", "-s", "44.1", "-b", "128", "-", "-"], input=pcm)

ogg = subprocess.check_output(["ffmpeg", "-v", "error", "-f", "s16le", "-ar", "44100",
                               "-ac", "2", "-i", "pipe:0", "-c:a", "vorbis", "-strict", "experimental",
                               "-f", "ogg", "pipe:1"], input=pcm[:44100*8])
buffer = io.BytesIO()
with wave.open(buffer, 'wb') as out:
    out.setparams((2, 2, 44100, 0, 'NONE', 'not compressed'))
    out.writeframes(pcm[:44100*4])
routes = {'/radio.ogg': ('audio/ogg', ogg), '/radio.mp3': ('audio/mpeg', clip), '/radio.wav': ('audio/wav', buffer.getvalue())}

# Exercise mono conversion, resampling and a padded metadata chunk.
mono = io.BytesIO()
with wave.open(mono, 'wb') as out:
    out.setparams((1, 1, 11025, 0, 'NONE', 'not compressed'))
    out.writeframes(bytes(v ^ 128 for v in pcm[1:44100*4:16]))
raw = mono.getvalue()
padded = raw[:4] + (len(raw)+2).to_bytes(4, 'little') + raw[8:12] + b'JUNK\x01\0\0\0x\0' + raw[12:]
routes['/mono.wav'] = ('audio/wav', padded)
routes['/bad.wav'] = ('audio/wav', raw[:22] + b'\0\0' + raw[24:])

for ext, fmt in [('aac', 'adts'), ('ts', 'mpegts')]:
    encoded = subprocess.check_output(["ffmpeg", "-v", "error", "-f", "s16le", "-ar", "44100",
                                       "-ac", "2", "-i", "pipe:0", "-c:a", "aac", "-f", fmt, "pipe:1"],
                                      input=pcm[:44100*4])
    routes['/radio.'+ext] = ('audio/aac', encoded)
routes.update({
    '/list.m3u': ('audio/x-mpegurl', b'#EXTM3U\nradio.mp3\n'),
    '/list.pls': ('audio/x-scpls', b'[playlist]\r\nFile1=/radio.ogg\r\n'),
    '/master.m3u8': ('application/vnd.apple.mpegurl', b'#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=128000\nmedia.m3u8\n'),
    '/media.m3u8': ('application/vnd.apple.mpegurl', b'#EXTM3U\n#EXT-X-TARGETDURATION:1\n#EXT-X-MEDIA-SEQUENCE:7\n#EXTINF:1,\nradio.ts\n#EXT-X-ENDLIST\n'),
    '/bad.m3u': ('audio/x-mpegurl', b'file:///etc/hosts\n'),
})

class Radio(BaseHTTPRequestHandler):
    def handle(self):
        try:
            super().handle()
        except (BrokenPipeError, ConnectionResetError):
            # Certificate rejection or early playback stop by the test client.
            pass

    def do_GET(self):
        if self.path == '/live.m3u8':
            manifest = b'#EXTM3U\n#EXT-X-TARGETDURATION:1\n#EXT-X-MEDIA-SEQUENCE:99\n#EXTINF:1,\nfirst.mp3\n'
            if getattr(self.server, 'live', False):
                manifest += b'#EXTINF:1,\nsecond.mp3\n#EXT-X-ENDLIST\n'
            self.server.live = True
            routes[self.path] = ('application/vnd.apple.mpegurl', manifest)
        if self.path == '/first.mp3':
            self.server.first = getattr(self.server, 'first', 0) + 1
            routes[self.path] = ('audio/mpeg', clip[:1600])
        if self.path == '/second.mp3':
            routes[self.path] = ('audio/mpeg', clip[1600:32000])
        if self.path == '/retry':
            if not getattr(self.server, 'retried', False):
                self.server.retried = True
                self.send_error(503)
                return
            self.path = '/radio.mp3'
        redirects = {'/redirect': 'list.m3u', '/loop': '/loop',
                     '/cross': 'http://localhost:%d/radio.mp3' % self.server.server_port}
        if hasattr(self.server, 'plain_port'):
            redirects['/downgrade'] = 'http://127.0.0.1:%d/radio.wav' % self.server.plain_port
        if self.path in redirects:
            self.send_response(302)
            self.send_header("Location", redirects[self.path])
            self.end_headers()
            return
        if self.path not in routes:
            self.send_error(404)
            return
        self.send_response(200)
        mime, body = routes[self.path]
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

if __name__ == "__main__":
    if sys.argv[1:2] != ["--test"]:
        ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1]) if len(sys.argv)>1 else 17932), Radio).serve_forever()
    else:
        with tempfile.TemporaryDirectory() as tmp:
            key, cert = tmp + "/key", tmp + "/cert"
            subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
                            "-subj", "/CN=127.0.0.1", "-addext", "subjectAltName=IP:127.0.0.1",
                            "-keyout", key, "-out", cert], check=True, stderr=subprocess.DEVNULL)
            tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            tls.load_cert_chain(cert, key)
            servers = [ThreadingHTTPServer(("127.0.0.1", 0), Radio) for _ in range(2)]
            servers[1].plain_port = servers[0].server_port
            servers[1].socket = tls.wrap_socket(servers[1].socket, server_side=True)
            for server in servers:
                threading.Thread(target=server.serve_forever, daemon=True).start()
            binary = sys.argv[2] if len(sys.argv) > 2 else "build/linux/mp_radio_test"
            subprocess.run([binary, *(str(s.server_port) for s in servers)],
                           env=dict(os.environ, CURL_CA_BUNDLE=cert), check=True)
            assert servers[0].first == 1, "Repeated an HLS segment on playlist refresh"
