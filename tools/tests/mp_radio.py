"""Loopback MP3 fixture for mp_visibility.pwn. Requires ffmpeg, lame and Python 3."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import subprocess

# Synthesise a repeating arpeggio. Keep it in memory and serve only this route.
source = ("aevalsrc=0.27*sin(2*PI*220*t)+0.20*sin(2*PI*330*t)"
          "+0.28*sin(2*PI*(440+110*mod(floor(t*4)\\,4))*t)*exp(-5*mod(t\\,0.25))"
          ":s=44100:d=24")
pcm = subprocess.check_output(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", source,
                                "-ac", "2", "-f", "s16le", "pipe:1"])
clip = subprocess.check_output(["lame", "--silent", "-r", "-s", "44.1", "-b", "128", "-", "-"], input=pcm)

class Radio(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path != "/radio.mp3":
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", "audio/mpeg")
        self.send_header("Content-Length", str(len(clip)))
        self.end_headers()
        try:
            self.wfile.write(clip)
        except (BrokenPipeError, ConnectionResetError):
            pass

if __name__ == "__main__":
    ThreadingHTTPServer(("127.0.0.1", 17932), Radio).serve_forever()
