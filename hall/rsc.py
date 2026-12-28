"""GTA V resources (.ydr, .ybn): read, change in place, write back."""
import struct, zlib
class Rsc:
    def __init__(s, path):
        b = open(path, 'rb').read(); s.head = b[:16]; s.d = bytearray(zlib.decompress(b[16:], -15))
        f = struct.unpack('<I', b[8:12])[0]
        n = (f >> 27 & 1) + (f >> 26 & 1) * 2 + (f >> 25 & 1) * 4 + (f >> 24 & 1) * 8 + (f >> 17 & 0x7F) * 16 + (f >> 11 & 0x3F) * 32 + (f >> 7 & 0xF) * 64 + (f >> 5 & 3) * 128 + (f >> 4 & 1) * 256
        s.vsize = (0x200 << (f & 0xF)) * n
    def u(s, o, f): return struct.unpack_from('<' + f, s.d, o)
    def w(s, o, f, *v): struct.pack_into('<' + f, s.d, o, *v)
    def p(s, o):
        a = s.u(o, 'Q')[0]
        return None if not a else (a & 0x0FFFFFFF) + (s.vsize if a >> 28 == 6 else 0)
    def save(s, path):
        c = zlib.compressobj(9, zlib.DEFLATED, -15); open(path, 'wb').write(s.head + c.compress(bytes(s.d)) + c.flush())
