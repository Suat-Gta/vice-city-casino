import json, struct
FMT = {5120: ('b', 1), 5121: ('B', 1), 5122: ('h', 2), 5123: ('H', 2), 5125: ('I', 4), 5126: ('f', 4)}
NUM = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}
class Glb:
    def __init__(s, path):
        b = open(path, 'rb').read(); n = struct.unpack('<I', b[12:16])[0]
        s.j = json.loads(b[20:20 + n]); s.b = b[28 + n:]
    def acc(s, i):
        a = s.j['accessors'][i]; v = s.j['bufferViews'][a['bufferView']]; f, z = FMT[a['componentType']]; k = NUM[a['type']]
        st = v.get('byteStride', z * k); o = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        r = [struct.unpack_from('<%d%s' % (k, f), s.b, o + st * i) for i in range(a['count'])]
        if a.get('normalized'):
            m = {'b': 127, 'B': 255, 'h': 32767, 'H': 65535}[f]; r = [tuple(max(-1, x / m) for x in t) for t in r]
        return [t[0] for t in r] if k == 1 else r
    def image(s, i):
        im = s.j['images'][i]; v = s.j['bufferViews'][im['bufferView']]; o = v.get('byteOffset', 0); return im.get('mimeType'), s.b[o:o + v['byteLength']]
