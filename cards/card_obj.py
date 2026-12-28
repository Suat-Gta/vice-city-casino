"""One playing card as a Wavefront OBJ: 63.5 x 88.9 mm, 0.35 mm thick, face up, the back underneath.
   In glTF's axes: x to the right, y up, the top of the card towards -z."""
W, L, H = 0.0635 / 2, 0.0889 / 2, 0.00035
CELL_W, CELL_H, CARD_W, CARD_H, SIZE = 256, 292, 208, 291, 2048


def uv(cell, u, v):  # u, v: 0..1 on the card, from its top left; OBJ counts v from below
    x = cell % 8 * CELL_W + 1 + u * (CARD_W - 2)
    y = cell // 8 * CELL_H + 1 + v * (CARD_H - 2)
    return x / SIZE, 1 - y / SIZE


def card(face, back=52):
    p, t, n, f = [], [], [], []

    def quad(corners, uvs, normal):
        i = len(p)
        p.extend(corners); t.extend(uvs); n.append(normal)
        k = len(n)
        for a in ((0, 1, 2), (0, 2, 3)):
            f.append(' '.join('%d/%d/%d' % (i + c + 1, i + c + 1, k) for c in a))

    quad([(-W, H, L), (W, H, L), (W, H, -L), (-W, H, -L)], [uv(face, 0, 1), uv(face, 1, 1), uv(face, 1, 0), uv(face, 0, 0)], (0, 1, 0))
    # seen from below, with the top still at -z, right and left are swapped
    quad([(W, 0, L), (-W, 0, L), (-W, 0, -L), (W, 0, -L)], [uv(back, 0, 1), uv(back, 1, 1), uv(back, 1, 0), uv(back, 0, 0)], (0, -1, 0))
    edge = [uv(55, 0.3 + 0.1 * i, 0.5) for i in range(4)]  # an empty cell: plain card
    quad([(-W, 0, L), (W, 0, L), (W, H, L), (-W, H, L)], edge, (0, 0, 1))
    quad([(W, 0, -L), (-W, 0, -L), (-W, H, -L), (W, H, -L)], edge, (0, 0, -1))
    quad([(W, 0, L), (W, 0, -L), (W, H, -L), (W, H, L)], edge, (1, 0, 0))
    quad([(-W, 0, -L), (-W, 0, L), (-W, H, L), (-W, H, -L)], edge, (-1, 0, 0))
    out = ['v %.6f %.6f %.6f' % v for v in p] + ['vt %.6f %.6f' % v for v in t] + ['vn %d %d %d' % v for v in n] + ['f ' + x for x in f]
    return '\n'.join(out) + '\n'


if __name__ == '__main__':
    import sys
    open(sys.argv[2], 'w').write(card(int(sys.argv[1])))
