"""Verify native mail against isolated TLS fixtures without installing trust."""

import base64
import email
from email import policy
from pathlib import Path
import socket
import ssl
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack


def smtp_fixture(listener, tls_context):
    client, _ = listener.accept()
    with tls_context.wrap_socket(client, server_side=True) as connection:
        with connection.makefile("rwb", buffering=0) as wire:
            wire.write(b"220 fixture.example.test ESMTP\r\n")
            for expected, response in (
                (b"EHLO", b"250-fixture.example.test\r\n250 AUTH PLAIN\r\n"),
                (b"AUTH PLAIN", b"235 Authentication succeeded\r\n"),
                (b"MAIL FROM:<test@example.test>", b"250 Sender accepted\r\n"),
                (b"RCPT TO:<recipient@example.test>", b"250 Recipient accepted\r\n"),
                (b"DATA", b"354 Send message\r\n"),
            ):
                request = wire.readline()
                if expected == b"AUTH PLAIN" and request.strip() == expected:
                    wire.write(b"334 \r\n")
                    request = expected + b" " + wire.readline().strip()
                assert request.startswith(expected), f"Expected command {expected!r}"
                if expected == b"AUTH PLAIN":
                    assert base64.b64decode(request.strip().split()[2]) == b"\0fixture-user\0fixture-pass"
                wire.write(response)

            data = bytearray()
            while (line := wire.readline()) and line != b".\r\n":
                data.extend(line)
            assert line, "Missing end of SMTP message"
            message = email.message_from_bytes(data, policy=policy.default)
            assert message["Subject"] == "Fixture mail"
            assert message.get_content().strip() == "Local-only fixture body."
            wire.write(b"250 Accepted\r\n")
            if wire.readline().startswith(b"QUIT"):
                wire.write(b"221 Bye\r\n")


def pop3_fixture(listener, tls_context):
    client, _ = listener.accept()
    with tls_context.wrap_socket(client, server_side=True) as connection:
        with connection.makefile("rwb", buffering=0) as wire:
            wire.write(b"+OK fixture POP3 ready\r\n")
            responses = {
                b"CAPA": b"+OK\r\nUSER\r\n.\r\n",
                b"USER fixture-user": b"+OK\r\n",
                b"PASS fixture-pass": b"+OK\r\n",
                b"LIST": b"+OK\r\n1 88\r\n2 101\r\n.\r\n",
                b"QUIT": b"+OK\r\n",
            }
            listed = False
            while (line := wire.readline()):
                command = line.strip()
                assert command in responses, "Unexpected POP3 command"
                wire.write(responses[command])
                if command == b"LIST":
                    listed = True
                if command == b"QUIT":
                    break
            assert listed


def imap_fixture(listener, tls_context):
    client, _ = listener.accept()
    with tls_context.wrap_socket(client, server_side=True) as connection:
        with connection.makefile("rwb", buffering=0) as wire:
            wire.write(b"* OK fixture IMAP ready\r\n")
            searched = False
            while (line := wire.readline()):
                tag, command = line.strip().split(b" ", 1)
                if command == b"CAPABILITY":
                    wire.write(b"* CAPABILITY IMAP4rev1 AUTH=PLAIN\r\n")
                elif command == b"AUTHENTICATE PLAIN":
                    wire.write(b"+ \r\n")
                    assert base64.b64decode(wire.readline().strip()) == b"\0fixture-user\0fixture-pass"
                elif command == b"SELECT INBOX":
                    wire.write(b"* 2 EXISTS\r\n* OK [UIDVALIDITY 1] Fixture\r\n")
                elif command == b"UID SEARCH ALL":
                    wire.write(b"* SEARCH 101 104\r\n")
                    searched = True
                elif command == b"LOGOUT":
                    wire.write(b"* BYE\r\n")
                    wire.write(tag + b" OK Complete\r\n")
                    break
                else:
                    raise AssertionError("Unexpected IMAP command")
                wire.write(tag + b" OK Complete\r\n")
            assert searched


def main():
    exe = Path(sys.argv[1]).resolve(strict=True)
    parent = exe.parent
    with tempfile.TemporaryDirectory(dir=parent, prefix="mail-fixture-") as folder:
        root = Path(folder)
        key = root / "tls-key.pem"
        cert = root / "tls-cert.pem"
        openssl_config = root / "openssl.cnf"
        openssl_config.write_text("[req]\ndistinguished_name = fixture_name\n[fixture_name]\n", encoding="ascii")
        subprocess.run(
            ("openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
             "-config", openssl_config,
             "-subj", "/CN=127.0.0.1", "-addext", "subjectAltName=IP:127.0.0.1",
             "-keyout", key, "-out", cert),
            check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(cert, key)
        with ExitStack() as resources, ThreadPoolExecutor() as worker:
            ports, futures = [], []
            for fixture in (smtp_fixture, pop3_fixture, imap_fixture):
                listener = resources.enter_context(socket.create_server(("127.0.0.1", 0)))
                listener.settimeout(16)
                ports.append(str(listener.getsockname()[1]))
                futures.append(worker.submit(fixture, listener, tls))
            result = subprocess.run((exe, root, ports[0], cert.as_posix(), *ports[1:]), timeout=24)
            for future in futures:
                future.result(timeout=16)
            result.check_returncode()
    print("Verified UTF-8 MIME, SMTP, POP3S, IMAPS, private process pipe, and DPAPI account reopen.")


if __name__ == "__main__":
    main()
