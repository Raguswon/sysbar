"""畫程式圖示：深色圓角方塊裡三條高低不同的長條。放大 8 倍算再縮小，邊緣才平順。"""
import struct, sys, zlib
import numpy as np


def draw(n):
    s = n * 8
    y, x = np.mgrid[0:s, 0:s] + .5
    def box(a, b, c, d, r):  # 左上右下（0–1），圓角
        a, b, c, d, r = (v * s for v in (a, b, c, d, r))
        dx, dy = np.maximum(np.maximum(a + r - x, x - (c - r)), 0), np.maximum(np.maximum(b + r - y, y - (d - r)), 0)
        return (dx * dx + dy * dy <= r * r) & (x >= a) & (x <= c) & (y >= b) & (y <= d)
    im = np.zeros((s, s, 4))
    for m, c in ((box(.03, .03, .97, .97, .22), (31, 41, 64)), (box(.2, .52, .36, .78, .05), (247, 163, 92)), (box(.42, .36, .58, .78, .05), (124, 196, 255)), (box(.64, .22, .8, .78, .05), (143, 227, 136))):
        im[m] = (*c, 255)
    im[..., :3] *= im[..., 3:] / 255
    im = im.reshape(n, 8, n, 8, 4).mean((1, 3))
    a = im[..., 3:]
    im[..., :3] = np.where(a > 0, im[..., :3] * 255 / np.maximum(a, 1e-9), 0)
    return im.round().astype(np.uint8)


def png(im):
    h, w = im.shape[:2]
    raw = b"".join(b"\0" + r.tobytes() for r in im)
    part = lambda k, d: struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
    return b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">2I5B", w, h, 8, 6, 0, 0, 0)) + part(b"IDAT", zlib.compress(raw, 9)) + part(b"IEND", b"")


sizes = (16, 20, 24, 32, 40, 48, 64, 256)
data = [png(draw(n)) for n in sizes]
at, head = 6 + 16 * len(sizes), struct.pack("<3H", 0, 1, len(sizes))
for n, d in zip(sizes, data):
    head += struct.pack("<4B2H2I", n % 256, n % 256, 0, 0, 1, 32, len(d), at)
    at += len(d)
open(sys.argv[1], "wb").write(head + b"".join(data))
