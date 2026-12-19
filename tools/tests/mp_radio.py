"""Loopback MP3, Ogg Vorbis and WAV fixture for mp_visibility.pwn. Requires ffmpeg, lame and Python 3."""
import io, wave, sys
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

class Radio(BaseHTTPRequestHandler):
    def do_GET(self):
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
    ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1]) if len(sys.argv)>1 else 17932), Radio).serve_forever()
