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
    openssl('x509', '-req', '-in', 'server.csr', '-CA', 'ca.pem', '-CAkey', 'ca.key', '-set_serial', '199', '-out', 'changed.pem', '-days', '2', '-extfile', 'extensions')
    changed = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    changed.load_cert_chain(root / 'changed.pem', root / 'server.key')
    expired = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    (root / 'index').touch()
    (root / 'serial').write_text('10\n')
    (root / 'ca.conf').write_text('[ca]\ndefault_ca=local\n[local]\ndatabase=index\nserial=serial\nnew_certs_dir=.\ncertificate=ca.pem\nprivate_key=ca.key\ndefault_md=sha256\npolicy=names\n[names]\ncommonName=supplied\n')
    openssl('ca', '-batch', '-config', 'ca.conf', '-in', 'server.csr', '-out', 'expired.pem', '-startdate', '20000101000000Z', '-enddate', '20010101000000Z', '-extfile', 'extensions')
    expired.load_cert_chain(root / 'expired.pem', root / 'server.key')
    (root / 'extensions').write_text('subjectAltName=DNS:localhost,IP:127.0.0.1\nextendedKeyUsage=clientAuth\nbasicConstraints=CA:FALSE\n')
    openssl('x509', '-req', '-in', 'server.csr', '-CA', 'ca.pem', '-CAkey', 'ca.key', '-CAcreateserial', '-out', 'purpose.pem', '-days', '2', '-extfile', 'extensions')
    purpose = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    purpose.load_cert_chain(root / 'purpose.pem', root / 'server.key')
    for backend in backends:
        cases = [
            ('localhost', str(root / 'ca.der'), '0', '0'),
            ('127.0.0.1', str(root / 'ca.der'), '0', '0'),
            ('wrong.example', str(root / 'ca.der'), '0', '8'),
            ('localhost', '-', '0', '8'),
            ('wrong.example', '-', '1', '0'),
            ('localhost', str(root / 'ca.der'), '1', '0'),
            ('localhost', '-', '2', '0'),
            ('localhost', '-', '3', '8'),
            ('localhost', '-', '7', '8'),
            ('localhost', '-', '8', '5'),
            ('localhost', str(root / 'ca.der'), '-1', '0'),
            ('localhost', '-', '-2', '7'),
            *([('wrong.example', str(root / 'ca.der'), '4', '8'), ('wrong.example', str(root / 'ca.der'), '5', '8')] if backend != '2' else []),
        ]
        for mode in [10, 11, 12, 13, 20, 21, 22]:
            cases.extend([('localhost', str(root / 'ca.der'), str(mode), '0'),
                          ('wrong.example', str(root / 'ca.der'), str(mode), '8')])
            if mode >= 20:
                cases.append(('-', str(root / 'ca.der'), str(mode), '0'))
        for mode in [30, 31, 32]:
            cases.append(('localhost', '-', str(mode), '8'))
        cases = [(*case, ctx) for case in cases]
        cases.extend([('localhost', str(root / 'ca.der'), '0', '8', expired),
                      ('localhost', str(root / 'ca.der'), '0', '8', purpose)])
        for identity, ca, unchecked, expected, server_context in cases:
            listener = socket.socket()
            listener.bind(('127.0.0.1', 0))
            listener.listen()
            listener.settimeout(10)
            port = listener.getsockname()[1]
            received = []

            def serve():
                try:
                    for attempt in range(2 if unchecked in ('4', '5') else 1):
                        conn, _ = listener.accept()
                        conn.settimeout(5)
                        try:
                            with conn:
                                mode = int(unchecked)
                                if mode == 8:
                                    threading.Event().wait(2)
                                    continue
                                greetings = [b'* OK local test\r\n', b'+OK local test\r\n', b'220 local test\r\n', b'200 local test\r\n']
                                if mode >= 20:
                                    conn.sendall(greetings[mode % 10])
                                    if mode % 10 == 2:
                                        ehlo = b''
                                        while not ehlo.endswith(b'\r\n'):
                                            ehlo += conn.recv(1)
                                        assert ehlo.startswith(b'EHLO '), ehlo
                                        conn.sendall(b'250-local test\r\n250 STARTTLS\r\n')
                                    command = b''
                                    while not command.endswith(b'\r\n'):
                                        data = conn.recv(1)
                                        if not data:
                                            raise OSError('closed before STARTTLS')
                                        command += data
                                    assert command.upper().endswith(b'STARTTLS\r\n') or command.upper().endswith(b'STLS\r\n'), command
                                    reply = [command.split()[0] + b' OK upgrade\r\n', b'+OK upgrade\r\n', b'220 upgrade\r\n'][mode % 10]
                                    conn.sendall(reply)
                                active_context = changed if unchecked == '5' and attempt else server_context
                                with active_context.wrap_socket(conn, server_side=True) as tls:
                                    if 10 <= mode < 20 and expected == '0':
                                        tls.sendall(greetings[mode % 10])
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
