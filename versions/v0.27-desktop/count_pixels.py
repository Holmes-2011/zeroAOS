#!/usr/bin/env python3
"""count_pixels.py <file.ppm> <x0> <y0> <x1> <y1> <r> <g> <b>
统计矩形里指定颜色 (r,g,b) 的像素个数，打印数字。
可选第 9 个参数是采样步长（默认 1）。纯标准库，CI 上也能跑
（v0.25：测试不再依赖 Pillow；QEMU screendump 默认就是 P6 PPM）。"""
import sys

data = open(sys.argv[1], 'rb').read()
assert data[:2] == b'P6', 'not a P6 ppm'

i = 2
vals = []
while len(vals) < 3:
    while data[i:i+1].isspace():
        i += 1
    if data[i:i+1] == b'#':
        while data[i:i+1] != b'\n':
            i += 1
        continue
    j = i
    while not data[j:j+1].isspace():
        j += 1
    vals.append(int(data[i:j]))
    i = j
while data[i:i+1].isspace():
    i += 1
w, h, maxv = vals
assert maxv == 255, 'only 8-bit ppm supported'

x0, y0, x1, y1, r, g, b = (int(a) for a in sys.argv[2:9])
step = int(sys.argv[9]) if len(sys.argv) > 9 else 1   # 可选采样步长（1 = 逐像素）
x0 = max(0, x0); y0 = max(0, y0)
x1 = min(w, x1); y1 = min(h, y1)
target = bytes((r, g, b))
n = 0
for y in range(y0, y1, step):
    row = i + y * w * 3
    for x in range(x0, x1, step):
        off = row + x * 3
        if data[off:off + 3] == target:
            n += 1
print(n)
