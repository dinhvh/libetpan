#!/usr/bin/env python3
"""Local TLS integration tests. Requires Python ssl, openssl CLI and fixture client."""
import pathlib
import socket
import ssl
import subprocess
import sys
import tempfile
import threading

client = str(pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else './tls-policy-client').resolve())
backends = sys.argv[2:] or ['0', '1', '2']
with tempfile.TemporaryDirectory(prefix='libetpan-tls-') as tmp:
    root = pathlib.Path(tmp)

    def openssl(*args):
        subprocess.run(['openssl', *args], cwd=root, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)

    openssl('req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', 'ca.key', '-out', 'ca.pem', '-days', '2', '-subj', '/CN=Local test CA')
    openssl('req', '-newkey', 'rsa:2048', '-nodes', '-keyout', 'server.key', '-out', 'server.csr', '-subj', '/CN=localhost')
    (root / 'extensions').write_text('subjectAltName=DNS:localhost,IP:127.0.0.1\nextendedKeyUsage=serverAuth\nbasicConstraints=CA:FALSE\n')
    openssl('x509', '-req', '-in', 'server.csr', '-CA', 'ca.pem', '-CAkey', 'ca.key', '-CAcreateserial', '-out', 'server.pem', '-days', '2', '-extfile', 'extensions')
    openssl('x509', '-in', 'ca.pem', '-outform', 'DER', '-out', 'ca.der')
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(root / 'server.pem', root / 'server.key')
    for backend in backends:
        for identity, ca, unchecked, expected in [
            ('localhost', str(root / 'ca.der'), '0', '0'),
            ('127.0.0.1', str(root / 'ca.der'), '0', '0'),
            ('wrong.example', str(root / 'ca.der'), '0', '8'),
            ('localhost', '-', '0', '8'),
            ('wrong.example', '-', '1', '0'),
            ('localhost', '-', '2', '0'),
            ('localhost', '-', '3', '8'),
            ('wrong.example', str(root / 'ca.der'), '4', '8'),
        ]:
            listener = socket.socket()
            listener.bind(('127.0.0.1', 0))
            listener.listen()
            listener.settimeout(10)
            port = listener.getsockname()[1]
            received = []

            def serve():
                try:
                    for attempt in range(2 if unchecked == '4' else 1):
                        conn, _ = listener.accept()
                        conn.settimeout(5)
                        try:
                            with conn:
                                with ctx.wrap_socket(conn, server_side=True) as tls:
                                    received.append(tls.recv(1024))
                        except (ssl.SSLError, OSError):
                            pass
                except (ssl.SSLError, TimeoutError, OSError):
                    pass
                finally:
                    listener.close()

            thread = threading.Thread(target=serve, daemon=True)
            thread.start()
            result = subprocess.run([client, backend, '127.0.0.1', str(port), identity, ca, unchecked, expected], timeout=15)
            if result.returncode == 77:
                listener.close()
                break
            thread.join(11)
            assert not thread.is_alive(), 'server did not terminate'
            assert result.returncode == 0, (backend, identity, ca)
            assert not any(received), 'application bytes sent before acceptance'
        else:
            print('TLS backend', backend, 'passed')
