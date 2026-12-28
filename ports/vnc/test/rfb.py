"""rfb.py - a small VNC client for the tests, written from the protocol's
description (RFB 3.8) and sharing nothing with LibVNCServer: raw pixels,
VNC authentication, keys, pointer, clipboard."""
import select, socket, struct, time, zlib

# ---- DES, for the one thing VNC still uses it for -------------------------
_IP = [58,50,42,34,26,18,10,2,60,52,44,36,28,20,12,4,62,54,46,38,30,22,14,6,64,56,48,40,32,24,16,8,57,49,41,33,25,17,9,1,59,51,43,35,27,19,11,3,61,53,45,37,29,21,13,5,63,55,47,39,31,23,15,7]
_FP = [_IP.index(i) + 1 for i in range(1, 65)]
_E = [32,1,2,3,4,5,4,5,6,7,8,9,8,9,10,11,12,13,12,13,14,15,16,17,16,17,18,19,20,21,20,21,22,23,24,25,24,25,26,27,28,29,28,29,30,31,32,1]
_P = [16,7,20,21,29,12,28,17,1,15,23,26,5,18,31,10,2,8,24,14,32,27,3,9,19,13,30,6,22,11,4,25]
_PC1 = [57,49,41,33,25,17,9,1,58,50,42,34,26,18,10,2,59,51,43,35,27,19,11,3,60,52,44,36,63,55,47,39,31,23,15,7,62,54,46,38,30,22,14,6,61,53,45,37,29,21,13,5,28,20,12,4]
_PC2 = [14,17,11,24,1,5,3,28,15,6,21,10,23,19,12,4,26,8,16,7,27,20,13,2,41,52,31,37,47,55,30,40,51,45,33,48,44,49,39,56,34,53,46,42,50,36,29,32]
_SB = [
 [14,4,13,1,2,15,11,8,3,10,6,12,5,9,0,7,0,15,7,4,14,2,13,1,10,6,12,11,9,5,3,8,4,1,14,8,13,6,2,11,15,12,9,7,3,10,5,0,15,12,8,2,4,9,1,7,5,11,3,14,10,0,6,13],
 [15,1,8,14,6,11,3,4,9,7,2,13,12,0,5,10,3,13,4,7,15,2,8,14,12,0,1,10,6,9,11,5,0,14,7,11,10,4,13,1,5,8,12,6,9,3,2,15,13,8,10,1,3,15,4,2,11,6,7,12,0,5,14,9],
 [10,0,9,14,6,3,15,5,1,13,12,7,11,4,2,8,13,7,0,9,3,4,6,10,2,8,5,14,12,11,15,1,13,6,4,9,8,15,3,0,11,1,2,12,5,10,14,7,1,10,13,0,6,9,8,7,4,15,14,3,11,5,2,12],
 [7,13,14,3,0,6,9,10,1,2,8,5,11,12,4,15,13,8,11,5,6,15,0,3,4,7,2,12,1,10,14,9,10,6,9,0,12,11,7,13,15,1,3,14,5,2,8,4,3,15,0,6,10,1,13,8,9,4,5,11,12,7,2,14],
 [2,12,4,1,7,10,11,6,8,5,3,15,13,0,14,9,14,11,2,12,4,7,13,1,5,0,15,10,3,9,8,6,4,2,1,11,10,13,7,8,15,9,12,5,6,3,0,14,11,8,12,7,1,14,2,13,6,15,0,9,10,4,5,3],
 [12,1,10,15,9,2,6,8,0,13,3,4,14,7,5,11,10,15,4,2,7,12,9,5,6,1,13,14,0,11,3,8,9,14,15,5,2,8,12,3,7,0,4,10,1,13,11,6,4,3,2,12,9,5,15,10,11,14,1,7,6,0,8,13],
 [4,11,2,14,15,0,8,13,3,12,9,7,5,10,6,1,13,0,11,7,4,9,1,10,14,3,5,12,2,15,8,6,1,4,11,13,12,3,7,14,10,15,6,8,0,5,9,2,6,11,13,8,1,4,10,7,9,5,0,15,14,2,3,12],
 [13,2,8,4,6,15,11,1,10,9,3,14,5,0,12,7,1,15,13,8,10,3,7,4,12,5,6,11,0,14,9,2,7,11,4,1,9,12,14,2,0,6,10,13,15,3,5,8,2,1,14,7,4,10,8,13,15,12,9,0,3,5,6,11]]

def des(key, data):
    bits = lambda b: [(x >> (7 - i)) & 1 for x in b for i in range(8)]
    k = [bits(key)[i - 1] for i in _PC1]
    c, d, keys = k[:28], k[28:], []
    for n in range(16):
        s = 1 if n in (0, 1, 8, 15) else 2
        c, d = c[s:] + c[:s], d[s:] + d[:s]
        keys.append([(c + d)[i - 1] for i in _PC2])
    out = b""
    for o in range(0, len(data), 8):
        b = bits(data[o:o + 8])
        b = [b[i - 1] for i in _IP]
        l, r = b[:32], b[32:]
        for sub in keys:
            e = [r[i - 1] ^ sub[j] for j, i in enumerate(_E)]
            f = []
            for s in range(8):
                v = e[s * 6:s * 6 + 6]
                x = _SB[s][(v[0] * 2 + v[5]) * 16 + v[1] * 8 + v[2] * 4 + v[3] * 2 + v[4]]
                f += [x >> 3 & 1, x >> 2 & 1, x >> 1 & 1, x & 1]
            l, r = r, [l[j] ^ f[i - 1] for j, i in enumerate(_P)]
        b = r + l
        b = [b[i - 1] for i in _FP]
        out += bytes(int("".join(map(str, b[i:i + 8])), 2) for i in range(0, 64, 8))
    return out

def vnc_key(password):
    p = password.encode("latin-1")[:8].ljust(8, b"\0")
    return bytes(int("{:08b}".format(x)[::-1], 2) for x in p)

class Refused(Exception): pass

class Client:
    RAW, COPY, CURSOR, SIZE, QEMU, EXTCLIP = 0, 1, -239, -223, -258, 0xC0A1E5CE - (1 << 32)
    def __init__(self, port, password="", encodings=(RAW, SIZE), login=True, source=None):
        self.s = socket.create_connection(("127.0.0.1", port), 10, source and (source, 0))
        self.s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.buf = b""
        self.cut, self.qemu, self.cursor, self.sizes, self.updates = [], False, None, [], 0
        if not login: return
        self.version = self.need(12)
        self.send(b"RFB 003.008\n")
        n = self.need(1)[0]
        if n == 0: raise Refused(self.need(struct.unpack(">I", self.need(4))[0]).decode())
        self.types = list(self.need(n))
        self.send(b"\x02" if password is not None else b"\x01")     # None: no password
        if password is not None:
            self.challenge = self.need(16)
            self.send(des(vnc_key(password), self.challenge))
        if struct.unpack(">I", self.need(4))[0] != 0:
            raise Refused(self.need(struct.unpack(">I", self.need(4))[0]).decode())
        self.send(b"\x01")
        self.w, self.h = struct.unpack(">HH", self.need(4))
        self.format = self.need(16)
        self.name = self.need(struct.unpack(">I", self.need(4))[0]).decode()
        # 32 bits, little endian, XRGB
        self.send(struct.pack(">B3xBBBBHHHBBB3x", 0, 32, 24, 0, 1, 255, 255, 255, 16, 8, 0))
        self.send(struct.pack(">BxH", 2, len(encodings)) + b"".join(struct.pack(">i", e) for e in encodings))
        self.fb = bytearray(self.w * self.h * 4)
    def send(self, b): self.s.sendall(b)
    def need(self, n):
        while len(self.buf) < n:
            d = self.s.recv(1 << 20)
            if not d: raise ConnectionError("closed")
            self.buf += d
        b, self.buf = self.buf[:n], self.buf[n:]
        return b
    def ask(self, incremental=1): self.send(struct.pack(">BBHHHH", 3, incremental, 0, 0, self.w, self.h))
    def message(self):
        t = self.need(1)[0]
        if t == 0:
            for _ in range(struct.unpack(">xH", self.need(3))[0]):
                x, y, w, h, e = struct.unpack(">HHHHi", self.need(12))
                if e == self.RAW:
                    d = self.need(w * h * 4)
                    for r in range(h):
                        o = ((y + r) * self.w + x) * 4
                        self.fb[o:o + w * 4] = d[r * w * 4:(r + 1) * w * 4]
                elif e == self.SIZE:
                    self.w, self.h = w, h
                    self.fb = bytearray(w * h * 4)
                    self.sizes.append((w, h))
                elif e == self.CURSOR:
                    self.cursor = (w, h, self.need(w * h * 4), self.need((w + 7) // 8 * h))
                elif e == self.QEMU: self.qemu = True
                else: raise ValueError("encoding %d" % e)
            self.updates += 1
        elif t == 2: pass
        elif t == 3:
            n = struct.unpack(">3xi", self.need(7))[0]
            if n >= 0: self.cut.append(("latin1", self.need(n)))
            else:
                d = self.need(-n)
                f = struct.unpack(">I", d[:4])[0]
                if f & 0x10000000 and not f & 0x01000000:                      # provide
                    z = zlib.decompressobj().decompress(d[4:])
                    m = struct.unpack(">I", z[:4])[0]
                    self.cut.append(("utf8", z[4:4 + m]))
                else: self.cut.append(("flags", f))
        else: raise ValueError("message %d" % t)
        return t
    def run(self, seconds, until=None):
        """Take what comes, asking for more picture, until the time is up or until() is true."""
        end = time.time() + seconds
        while time.time() < end:
            if until and until(): return True
            if self.buf or select.select([self.s], [], [], 0.02)[0]:
                if self.message() == 0: self.ask()
        return bool(until and until())
    def pixel(self, x, y):
        o = (y * self.w + x) * 4
        return int.from_bytes(self.fb[o:o + 3], "little")
    def key(self, sym, down): self.send(struct.pack(">BBxxI", 4, down, sym))
    def tap(self, *syms):
        for s in syms: self.key(s, 1)
        for s in reversed(syms): self.key(s, 0)
    def qkey(self, sym, code, down): self.send(struct.pack(">BBHII", 255, 0, down, sym, code))
    def pointer(self, x, y, buttons=0): self.send(struct.pack(">BBHH", 5, buttons, x, y))
    def cut_text(self, latin1): self.send(struct.pack(">BxxxI", 6, len(latin1)) + latin1)
    def cut_utf8(self, text):
        d = text.encode() + b"\0"
        z = zlib.compress(struct.pack(">I", len(d)) + d)
        self.send(struct.pack(">Bxxxi", 6, -(4 + len(z))) + struct.pack(">I", 0x10000001) + z)
    def close(self): self.s.close()
