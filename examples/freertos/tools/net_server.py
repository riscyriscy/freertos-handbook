#!/usr/bin/env python3
"""A server for the networking programs, on the loopback address of the host: a UDP echo on
port 7777 and a TCP source on port 7778 that answers a request for N bytes with N bytes. The user
mode network of QEMU shows the host to the program as 10.0.2.2. The server runs until it is
terminated."""

import socketserver
import threading


class UdpEcho(socketserver.BaseRequestHandler):
    def handle(self):
        data, sock = self.request
        sock.sendto(data, self.client_address)


class TcpSource(socketserver.BaseRequestHandler):
    """A request is a count of 4 bytes, big endian. The reply is that many bytes, byte i of which
    is (i * 7 + 3) modulo 256."""

    def handle(self):
        while True:
            request = self.request.recv(4)
            if len(request) < 4:
                break
            count = int.from_bytes(request, "big")
            self.request.sendall(bytes((i * 7 + 3) & 0xFF for i in range(count)))


class ReusingTcp(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


def main():
    udp = socketserver.UDPServer(("127.0.0.1", 7777), UdpEcho)
    tcp = ReusingTcp(("127.0.0.1", 7778), TcpSource)
    threading.Thread(target=udp.serve_forever, daemon=True).start()
    print("server ready: udp 7777, tcp 7778", flush=True)
    tcp.serve_forever()


if __name__ == "__main__":
    main()
