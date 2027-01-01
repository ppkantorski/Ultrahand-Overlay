#!/usr/bin/env python3
"""
File: uaw_decode.py
Author: ppkantorski
Description:
    This script is a reference decoder for Ultrahand animated wallpapers (.uaw). It writes
    the decoded frames as raw RGB24 (448x720, or 672x1080 for a Switch 2 HiDPI one)
    to stdout, or with --mp4 OUT as a video.
    It mirrors what the overlay does and is used to check files made by make_uaw.py.

    For the latest updates and contributions, visit the project's GitHub repository.
    (GitHub Repository: https://github.com/ppkantorski/Ultrahand-Overlay)

    Note: Please be aware that this notice cannot be altered or removed. It is a part
    of the project's documentation and must remain intact.
    
Licensed under CC-BY-NC-SA-4.0
Copyright (c) 2026-2027 ppkantorski
"""

import struct, sys
import numpy as np
W, H = 448, 720; BW, BH = W // 4, H // 4; NBLK = BW * BH
SIZES = ((448, 720), (672, 1080))      # 672x1080: Switch 2 HiDPI

def frames(path):
    with open(path, 'rb') as fh: head = fh.read(4)
    if head != b'UAW1':
        sys.exit(f'{path} is not a .uaw file. To convert a video, use make_uaw.py:\n'
                 f'    python3 make_uaw.py {path}')
    d = open(path, 'rb').read()
    magic, w, h, num, den, n, maxrec, first = struct.unpack('<4sHHHHIII', d[:24])
    if (w, h) not in SIZES: sys.exit(f'{path}: unexpected size {w}x{h}')
    global W, H, BW, BH, NBLK
    W, H = w, h; BW, BH = W // 4, H // 4; NBLK = BW * BH
    img = np.zeros((H, W, 3), np.uint8); p = first
    for _ in range(n):
        ln = struct.unpack('<I', d[p:p + 4])[0]; r = d[p + 4:p + 4 + ln]; p += 4 + ln
        kind = r[0]
        if kind == 0:
            yield img; continue
        if kind == 1:
            idx_list = np.arange(NBLK); q = 1
        else:
            dx, dy = struct.unpack('<bb', r[1:3])
            if dx or dy:
                src = img.copy()
                sx0, sx1 = max(0, -dx), W - max(0, dx); sy0, sy1 = max(0, -dy), H - max(0, dy)
                img[sy0 + dy:sy1 + dy, sx0 + dx:sx1 + dx] = src[sy0:sy1, sx0:sx1]
            if kind == 2:
                bm = np.frombuffer(r[3:3 + (NBLK + 7) // 8], np.uint8)
                idx_list = np.flatnonzero(np.unpackbits(bm, bitorder='little')[:NBLK]); q = 3 + (NBLK + 7) // 8
            else:
                nr = struct.unpack('<H', r[3:5])[0]; q = 5; pos = 0; lst = []
                for _ in range(nr):
                    sk, cnt = struct.unpack('<HH', r[q:q + 4]); q += 4
                    pos += sk; lst.extend(range(pos, pos + cnt)); pos += cnt
                idx_list = np.array(lst, dtype=np.int64)
        blk = np.frombuffer(r[q:q + 10 * len(idx_list)], np.uint8).reshape(-1, 10)
        c0 = blk[:, 0:3].astype(np.int32); c1 = blk[:, 3:6].astype(np.int32)
        pal = np.stack([c0, c1, (2 * c0 + c1) // 3, (c0 + 2 * c1) // 3], 1)
        bits = blk[:, 6:10].copy().view('<u4')[:, 0]
        ix = (bits[:, None] >> (2 * np.arange(16))) & 3
        px = np.take_along_axis(pal, ix[:, :, None].repeat(3, 2), 1).astype(np.uint8)
        by, bx = idx_list // BW, idx_list % BW
        for k in range(16):
            img[by * 4 + k // 4, bx * 4 + k % 4] = px[:, k]
        yield img

if __name__ == '__main__':
    if len(sys.argv) != 2 or sys.argv[1].startswith('-'):
        sys.exit('usage: python3 uaw_decode.py file.uaw > frames.rgb24   (448x720 or 672x1080 RGB24 frames)\n'
                 'To convert a video into a .uaw, use make_uaw.py.')
    out = sys.stdout.buffer
    for f in frames(sys.argv[1]): out.write(f.tobytes())
