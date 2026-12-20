"""Run after make multiplayer-test. Uses only loopback and disposable test keys."""
from http.server import BaseHTTPRequestHandler, HTTPServer
import os
from pathlib import Path
import ssl
import subprocess
import tempfile
import threading


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/start':
            self.send_response(302)
            self.send_header('Location', self.server.destination)
            self.end_headers()
        elif self.path == '/model':
            self.send_response(200)
            self.end_headers()
            self.wfile.write(self.server.body)
        else:
            self.send_error(404)


def certificate(root, name, address):
    key, cert = root / (name + '.key'), root / (name + '.crt')
    subprocess.run(['openssl', 'req', '-new', '-newkey', 'rsa:2048', '-nodes', '-x509',
                    '-days', '1', '-subj', '/CN=fixture', '-addext', 'subjectAltName=IP:' + address,
                    '-keyout', key, '-out', cert], stderr=subprocess.PIPE, check=True)
    return cert, key


def trial(root, pair, trusted, expected='', destination='/model', body=b'123456789', version=None):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(*pair)
    if version:
        ctx.minimum_version = ctx.maximum_version = version
    with HTTPServer(('127.0.0.1', 0), Handler) as server:
        server.socket = ctx.wrap_socket(server.socket, server_side=True)
        server.destination, server.body = destination, body
        worker = threading.Thread(target=server.serve_forever, args=(.02,))
        worker.start()
        path = root / 'asset.dff'
        try:
            result = subprocess.run(['build/multiplayer-test', '--https', str(server.server_port), path],
                                    env=dict(os.environ, SSL_CERT_FILE=str(trusted)), timeout=10,
                                    capture_output=True, text=True)
        finally:
            server.shutdown()
            worker.join()
        assert not path.with_suffix('.dff.part').exists()
        if expected:
            assert result.returncode == 1 and expected in result.stderr and not path.exists(), result
        else:
            assert result.returncode == 0 and path.read_bytes() == body, result
            path.unlink()


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        good = certificate(root, 'valid', '127.0.0.1')
        wrong = certificate(root, 'wrong', '127.0.0.2')
        trial(root, good, good[0], version=ssl.TLSVersion.TLSv1_3)
        trial(root, good, good[0], version=ssl.TLSVersion.TLSv1_2)
        trial(root, wrong, wrong[0], 'DL TLS CERTIFICATE ERROR')
        trial(root, good, wrong[0], 'DL TLS CERTIFICATE ERROR')
        trial(root, good, good[0], 'DL TLS DOWNGRADE BLOCKED', 'http://127.0.0.1:7777/model')
        trial(root, good, good[0], 'DL CHECKSUM MISMATCH', body=b'123456780')
        print('HTTPS transfer, redirect, identity, trust, downgrade, CRC and cleanup OK')
