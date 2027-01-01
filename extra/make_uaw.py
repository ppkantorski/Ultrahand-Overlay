#!/usr/bin/env python3
"""
File: make_uaw.py
Author: ppkantorski
Description:
    This script converts a video or animated GIF into an Ultrahand animated wallpaper
    (.uaw). The options and the .uaw file format are described below in USAGE (also
    shown by --help).

    For the latest updates and contributions, visit the project's GitHub repository.
    (GitHub Repository: https://github.com/ppkantorski/Ultrahand-Overlay)

    Note: Please be aware that this notice cannot be altered or removed. It is a part
    of the project's documentation and must remain intact.
    
Licensed under CC-BY-NC-SA-4.0
Copyright (c) 2026-2027 ppkantorski
"""

USAGE = """
make_uaw.py -- converts a video into an Ultrahand animated wallpaper (.uaw).

Input: anything ffmpeg reads -- MP4, MOV, MKV, WEBM, animated GIF, ... -- or an existing
.uaw (to re-trim it, change its frame rate or quality). See-through areas (GIF, some MOV /
WEBM) become black: .uaw pixels are opaque.

    python3 make_uaw.py input.mp4 [output.uaw] [--anchor A] [--offset-x X] [--offset-y Y]
                                               [--start S] [--duration D] [--fps N] [--quality Q]
                                               [--size 672x1080]

A 448x720 window of the video is used pixel for pixel (no scaling). --anchor places it:
center (default), top, bottom, left, right, or a pair such as bottom-left / top-right.
--offset-x / --offset-y then move it by that many pixels (+x right, +y down), clamped to
the video. A video smaller than 448x720 is placed on black the same way.
--start / --duration (seconds) take only part of the video, e.g. to cut a still intro
that would otherwise pause every loop.
A .uaw input keeps its own size: --anchor / --offset-x / --offset-y do nothing for it
(to re-frame one, use the wallpaper designer). uaw_decode.py must sit next to this script.
Requires ffmpeg and numpy.

--size 672x1080 makes a Switch 2 HiDPI wallpaper instead (a 672x1080 window, same rules),
drawn pixel for pixel with HiDPI on. It plays only with HiDPI on (overlays without HiDPI
show no wallpaper for it).

.uaw format (little-endian), version 1
  header, 32 bytes:
    char[4] "UAW1"; u16 width (448, or 672); u16 height (720, or 1080); u16 fpsNum; u16 fpsDen;
    u32 frameCount; u32 maxRecordBytes; u32 firstFrameOffset (32); u8 reserved[8]
  frame records, frameCount of them, each:
    u32 payloadBytes, then the payload:
    u8 kind:
      0 REPEAT  the picture stays as it is
      1 KEY     every block, raster order (block = 4x4 px)
      2 DELTA   s8 dx, s8 dy  -- shift the whole current picture by (dx, dy) first
                               (pixels shifted in from outside keep their old value)
                u8 changed[ceil(blocks / 8)] -- bit i (LSB first): block i follows
                then one block per set bit, raster order
      3 DELTA   as 2, but the changed blocks are given as runs instead of a bitmap
                (whichever is smaller): u16 runs, then runs x (u16 skip, u16 count) --
                skip blocks, then `count` blocks follow; positions continue from the
                previous run. Then the blocks of all runs, in order.
  block, 10 bytes: u8 c0[3], u8 c1[3] (RGB888), u32 indices (2 bits per pixel, pixel 0 in
    the low bits, rows top to bottom); palette = c0, c1, (2*c0 + c1) / 3, (c0 + 2*c1) / 3
    (integer division, per channel). All pixels are opaque.
  The last record is followed by nothing; playback loops by seeking to record 0 (KEY).
"""
import argparse, os, struct, subprocess, sys
import numpy as np

W, H = 448, 720
BW, BH = W // 4, H // 4
NBLK = BW * BH
SIZES = ((448, 720), (672, 1080))      # the overlay's frame; 672x1080: Switch 2 HiDPI

def set_size(w, h):
    """Picture size for this run (also called in each worker process)."""
    global W, H, BW, BH, NBLK
    W, H = w, h
    BW, BH = W // 4, H // 4
    NBLK = BW * BH

def is_uaw(path):
    with open(path, 'rb') as fh: return fh.read(4) == b'UAW1'

def probe_stream(path):
    """ffprobe's facts about the first video stream, as a dict of strings."""
    out = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-show_entries',
                          'stream=codec_name,width,height,pix_fmt,r_frame_rate,avg_frame_rate',
                          '-of', 'default=noprint_wrappers=1', path],
                         capture_output=True, text=True, check=True).stdout
    info = dict(line.split('=', 1) for line in out.splitlines() if '=' in line)
    if 'width' not in info: sys.exit(f'{path}: no video found')
    return info

def has_alpha(pix_fmt):
    return pix_fmt.startswith(('yuva', 'gbrap', 'rgba', 'bgra', 'argb', 'abgr', 'ya')) or pix_fmt == 'pal8'

def probe(path):
    """(width, height, fps numerator, fps denominator) of a video or a .uaw."""
    if is_uaw(path):
        with open(path, 'rb') as fh: _, w, h, num, den = struct.unpack('<4sHHHH', fh.read(12))
        return w, h, num, den
    info = probe_stream(path)
    rate = info['r_frame_rate']
    if rate in ('0/0', 'N/A', ''): rate = info['avg_frame_rate']
    num, den = (int(x) for x in rate.split('/'))
    if info.get('codec_name') == 'gif':
        # a GIF has a delay per frame, not a rate (r_frame_rate is only a common multiple,
        # e.g. 359/12): use frames / length, so a steady GIF keeps one frame per frame
        out = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-count_packets',
                              '-show_entries', 'stream=nb_read_packets:format=duration',
                              '-of', 'default=noprint_wrappers=1', path],
                             capture_output=True, text=True, check=True).stdout
        g = dict(line.split('=', 1) for line in out.splitlines() if '=' in line)
        try:
            from fractions import Fraction
            fr = Fraction(int(g['nb_read_packets']) * 100, round(float(g['duration']) * 100))
            if fr > 0: num, den = fr.numerator, fr.denominator
        except (KeyError, ValueError, ZeroDivisionError):
            pass
    if num <= 0 or den <= 0: sys.exit(f'{path}: unknown frame rate; give one with --fps')
    return int(info['width']), int(info['height']), num, den

def uaw_frames(path, fps, limit=0, start=0.0, duration=0.0):
    """Frames of an existing .uaw (its own size, see main), optionally cut and re-timed."""
    try:
        from uaw_decode import frames as decode
    except ImportError:
        sys.exit('a .uaw input needs uaw_decode.py next to make_uaw.py')
    _, _, num, den = probe(path)
    src = num / den
    step = src / fps if fps else 1.0                   # source frames per output frame
    first = round(start * src)
    end = first + round(duration * src) if duration > 0 else None
    k = 0; want = first
    for i, img in enumerate(decode(path)):
        if end is not None and i >= end: break
        while i == want:                               # (repeats a frame when fps is raised)
            yield img.copy()                           # the decoder reuses its picture
            k += 1
            if limit and k >= limit: return
            want = first + int(k * step + 1e-9)

def anchor_fractions(anchor):
    ax, ay = 0.5, 0.5
    for part in anchor.lower().replace('_', '-').split('-'):
        if part == 'top': ay = 0.0
        elif part == 'bottom': ay = 1.0
        elif part == 'left': ax = 0.0
        elif part == 'right': ax = 1.0
        elif part not in ('center', 'centre', 'middle'): sys.exit(f'unknown --anchor part: {part}')
    return ax, ay

def frames(path, fps, limit=0, anchor='center', offx=0, offy=0, start=0.0, duration=0.0):
    if is_uaw(path):
        if anchor != 'center' or offx or offy:
            print(f'note: a .uaw is already {W}x{H}; --anchor / --offset-x / --offset-y are ignored', file=sys.stderr)
        yield from uaw_frames(path, fps, limit, start, duration)
        return
    w, h, num, den = probe(path)
    info = probe_stream(path)
    ax, ay = anchor_fractions(anchor)
    vf = []
    # see-through pixels (GIF, some MOV / WEBM): over black, not whatever colour hides there
    if has_alpha(info.get('pix_fmt', '')): vf.append('format=gbrap,premultiply=inplace=1')
    if fps: vf.append(f'fps={fps}')
    # a GIF's frames have their own delays: resample to the steady rate the .uaw will play at
    elif info.get('codec_name') == 'gif': vf.append(f'fps={num}/{den}')
    # pixel for pixel: crop what's larger, pad what's smaller, both placed by the anchor
    cw, ch = min(w, W), min(h, H)
    x0 = min(max(round((w - cw) * ax) + offx, 0), w - cw)
    y0 = min(max(round((h - ch) * ay) + offy, 0), h - ch)
    vf.append(f'crop={cw}:{ch}:{x0}:{y0}')
    if cw < W or ch < H:
        px = min(max(round((W - cw) * ax) - offx, 0), W - cw)
        py = min(max(round((H - ch) * ay) - offy, 0), H - ch)
        vf.append(f'pad={W}:{H}:{px}:{py}:black')
    print(f'source {w}x{h}: using x {x0}..{x0 + cw}, y {y0}..{y0 + ch}', file=sys.stderr)
    # video only: -an / -sn / -dn keep ffmpeg from even reading audio, subtitles, data
    cut = (['-ss', f'{start:.6f}'] if start > 0 else []) + (['-t', f'{duration:.6f}'] if duration > 0 else [])
    p = subprocess.Popen(['ffmpeg', '-v', 'error'] + cut + ['-i', path, '-map', '0:v:0', '-an', '-sn', '-dn',
                          '-vf', ','.join(vf)] +
                         (['-frames:v', str(limit)] if limit else []) + ['-f', 'rawvideo',
                          '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
    n = W * H * 3
    while True:
        b = p.stdout.read(n)
        if len(b) < n: break
        yield np.frombuffer(b, np.uint8).reshape(H, W, 3)
    p.wait()
    return

def to_blocks(img):          # (H,W,3) -> (NBLK,16,3) raster block order
    return img.reshape(BH, 4, BW, 4, 3).transpose(0, 2, 1, 3, 4).reshape(NBLK, 16, 3)

def from_blocks(blk):
    return blk.reshape(BH, BW, 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(H, W, 3)

def palette(c0, c1):         # (N,3) int -> (N,4,3)
    c0 = c0.astype(np.int32); c1 = c1.astype(np.int32)
    return np.stack([c0, c1, (2 * c0 + c1) // 3, (c0 + 2 * c1) // 3], axis=1)

def encode_blocks(px):
    """px (N,16,3) uint8 -> (c0, c1, idx (N,16), decoded (N,16,3))."""
    p = px.astype(np.float32)
    mean = p.mean(axis=1, keepdims=True)
    d = p - mean
    cov = np.matmul(d.transpose(0, 2, 1), d)                        # 3x3 per block
    # principal axis by power iteration (falls back to luma for flat blocks)
    v = np.ones((len(px), 3), np.float32) / np.sqrt(3)
    for _ in range(8):
        v = np.einsum('nij,nj->ni', cov, v)
        v /= np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-6)
    t = np.einsum('nki,ni->nk', d, v)
    lo, hi = t.min(axis=1), t.max(axis=1)
    m = mean[:, 0]
    pf = px.astype(np.float32)
    p2 = (pf * pf).sum(axis=2)                                      # |p|^2, N x 16
    best = None
    # try the full range and a slightly inset range; keep the lower-error fit per block
    for f in (0.0, 0.08):
        a = lo + (hi - lo) * f; b = hi - (hi - lo) * f
        c0 = np.clip(np.rint(m + v * a[:, None]), 0, 255).astype(np.uint8)
        c1 = np.clip(np.rint(m + v * b[:, None]), 0, 255).astype(np.uint8)
        pal = palette(c0, c1)
        # squared distance pixel -> palette entry, |p|^2 - 2 p.c + |c|^2: integers below
        # 2^24, so float32 (batched matmul) is exact
        palf = pal.astype(np.float32)
        e = p2[:, :, None] - 2 * np.matmul(pf, palf.transpose(0, 2, 1)) + (palf * palf).sum(axis=2)[:, None, :]
        idx = e.argmin(axis=2)
        err = np.take_along_axis(e, idx[:, :, None], 2)[:, :, 0].sum(axis=1)
        if best is None:
            best = [c0, c1, idx, err]
        else:
            better = err < best[3]
            for k, val in enumerate((c0, c1, idx, err)): best[k][better] = val[better]
    c0, c1, idx, _ = best
    dec = np.take_along_axis(palette(c0, c1), idx[:, :, None].repeat(3, 2), 1).astype(np.uint8)
    return c0, c1, idx, dec

def pack_blocks(c0, c1, idx):
    bits = (idx.astype(np.uint32) << (2 * np.arange(16, dtype=np.uint32))).sum(axis=1, dtype=np.uint64).astype('<u4')
    rec = np.zeros((len(c0), 10), np.uint8)
    rec[:, 0:3] = c0; rec[:, 3:6] = c1; rec[:, 6:10] = bits.view(np.uint8).reshape(-1, 4)
    return rec.tobytes()

def encode_runs(mask):
    """Changed-block list as u16 run count + (u16 skip, u16 count) pairs (NBLK < 65536)."""
    m = np.concatenate(([False], mask, [False])).astype(np.int8)
    edges = np.flatnonzero(np.diff(m))
    starts, ends = edges[0::2], edges[1::2]
    skips = starts - np.concatenate(([0], ends[:-1]))
    pairs = np.stack([skips, ends - starts], axis=1).astype('<u2')
    return struct.pack('<H', len(pairs)) + pairs.tobytes()

def shift(img, dx, dy):      # what the decoder does: shift in place, uncovered pixels stay
    out = img.copy()
    sx0, sx1 = max(0, -dx), W - max(0, dx); sy0, sy1 = max(0, -dy), H - max(0, dy)
    out[sy0 + dy:sy1 + dy, sx0 + dx:sx1 + dx] = img[sy0:sy1, sx0:sx1]
    return out

def best_shift(prev, cur, last=(0, 0), rng=16):
    """Whole-picture shift (dx, dy) that best maps prev onto cur, or (0, 0).
    Candidates: an estimate from 1-D comparisons of the column and row sums (cheap) and the
    previous frame's shift (scrolling is steady), each with its 8 neighbours. Only those
    and "no shift" are compared on the picture itself (every 4th row)."""
    g0 = prev.astype(np.int32).sum(axis=2); g1 = cur.astype(np.int32).sum(axis=2)

    def best_1d(a, b, r):
        best = (np.abs(a - b).mean(), 0)
        n = len(a)
        for d in range(-r, r + 1):
            if d == 0: continue
            e = np.abs(a[max(0, -d):n - max(0, d)] - b[max(0, d):n - max(0, -d)]).mean()
            if e < best[0]: best = (e, d)
        return best[1]

    dx0 = best_1d(g0.sum(axis=0), g1.sum(axis=0), rng)
    dy0 = best_1d(g0.sum(axis=1), g1.sum(axis=1), rng // 2)

    def err(dx, dy):
        a = g0[max(0, -dy):H - max(0, dy):4, max(0, -dx):W - max(0, dx)]
        b = g1[max(0, dy):H - max(0, -dy):4, max(0, dx):W - max(0, -dx)]
        return np.abs(a - b).mean()

    best = (err(0, 0), 0, 0); tried = {(0, 0)}
    for cx, cy in ((dx0, dy0), last):
        for dy in (cy - 1, cy, cy + 1):
            for dx in (cx - 1, cx, cx + 1):
                if (dx, dy) in tried or abs(dx) > rng or abs(dy) > rng // 2: continue
                tried.add((dx, dy))
                e = err(dx, dy)
                if e < best[0]: best = (e, dx, dy)
    return best[1], best[2]

def block_max(err):            # (H, W) per-pixel error -> (NBLK,) per-block max
    return err.reshape(BH, 4, BW, 4).max(axis=(1, 3)).reshape(-1)

def absdiff(a, b):             # |a - b| per channel, max over channels (uint8, no widening)
    return (np.maximum(a, b) - np.minimum(a, b)).max(axis=2)

def encode_some(img, mask):
    """Encode the blocks of img selected by mask (all if mask is None)."""
    blocks = to_blocks(img)
    if mask is not None: blocks = blocks[mask]
    c0, c1, idx, dec = encode_blocks(blocks)
    return c0, c1, idx.astype(np.uint8), dec

def analyse(cur, prev, dx, dy, quality):
    """Worker: which blocks' source content changed (after the shift), and their encoding.
    Frame 0 (prev None): every block."""
    if prev is None:
        return None, encode_some(cur, None)
    srcPrev = shift(prev, dx, dy) if (dx or dy) else prev
    srcChg = block_max(absdiff(cur, srcPrev)) > max(3, quality // 2)
    return srcChg, encode_some(cur, srcChg)

def analysed_frames(src, quality, jobs):
    """Yields (frame, dx, dy, srcChg, encoded) in order. The parts that depend only on the
    source -- the shift to the previous frame and which blocks' content changed after it
    (srcChg) -- are found here, in order; the slow part, encoding those blocks, runs in
    worker processes a few frames ahead. Only these blocks can ever be re-sent, so hardly
    any encoding is wasted."""
    from concurrent.futures import ProcessPoolExecutor
    from collections import deque
    # (the workers start fresh on macOS / Windows: they are given the size)
    ex = ProcessPoolExecutor(max_workers=jobs, initializer=set_size, initargs=(W, H)) if jobs > 1 else None
    pending = deque(); prev = None; last = (0, 0)
    def out(item):
        c, dx, dy, r = item
        srcChg, enc = r.result() if ex else r
        return c, dx, dy, srcChg, enc
    try:
        for cur in src:
            dx = dy = 0
            if prev is not None:
                dx, dy = best_shift(prev, cur, last)       # sequential: uses the last shift
                if dx or dy: last = (dx, dy)
            args = (cur, prev, dx, dy, quality)
            pending.append((cur, dx, dy, ex.submit(analyse, *args) if ex else analyse(*args)))
            prev = cur
            if len(pending) > 2 * max(jobs, 1): yield out(pending.popleft())
        while pending: yield out(pending.popleft())
    finally:
        if ex: ex.shutdown(cancel_futures=True)

def main():
    ap = argparse.ArgumentParser(description=USAGE, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('input'); ap.add_argument('output', nargs='?')
    ap.add_argument('--anchor', default='center',
                    help='where the window sits: center, top, bottom, left, right, or e.g. bottom-left')
    ap.add_argument('--offset-x', type=int, default=0, help='move the window right (+) / left (-) by pixels')
    ap.add_argument('--offset-y', type=int, default=0, help='move the window down (+) / up (-) by pixels')
    ap.add_argument('--start', type=float, default=0.0, help='start this many seconds into the video')
    ap.add_argument('--duration', type=float, default=0.0, help='use only this many seconds (default: to the end)')
    ap.add_argument('--fps', type=float, default=0, help='output frame rate (default: the video\'s own)')
    ap.add_argument('--quality', type=int, default=10,
                    help='max per-channel error a block may keep before it is re-sent (lower = better / larger; default 10)')
    ap.add_argument('--frames', type=int, default=0, help='convert only this many frames (testing)')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 1,
                    help='worker processes for block encoding (default: all CPU cores)')
    ap.add_argument('--preview', help='also write the decoded result as an .mp4 (side by side with the source)')
    ap.add_argument('--size', default=None,
                    help='448x720 (default) or 672x1080 (Switch 2 HiDPI)')
    ap.add_argument('--dump', help=argparse.SUPPRESS)   # raw decoded frames (testing)
    a = ap.parse_args()
    size = None
    if a.size:
        try: size = tuple(int(v) for v in a.size.lower().split('x'))
        except ValueError: size = None
        if size not in SIZES: sys.exit(f'--size must be 448x720 or 672x1080, not {a.size}')
    if is_uaw(a.input):                                 # a .uaw keeps its size
        w, h, _, _ = probe(a.input)
        if (w, h) not in SIZES: sys.exit(f'{a.input}: unsupported size {w}x{h}')
        if size and size != (w, h): sys.exit(f'{a.input} is {w}x{h}; it can\'t be made {size[0]}x{size[1]}')
        size = (w, h)
    set_size(*(size or SIZES[0]))
    out = a.output or a.input.rsplit('.', 1)[0] + '.uaw'
    from fractions import Fraction
    _, _, num, den = probe(a.input)
    fr = Fraction(a.fps) if a.fps else Fraction(num, den)
    # the header stores the rate as two u16: use the closest fraction that fits
    # (e.g. 1000000/33333 -> 30, 30000/1001 stays)
    if fr.numerator > 65535 or fr.denominator > 65535:
        fr = fr.limit_denominator(1001)
    if not (0 < fr.numerator <= 65535 and 0 < fr.denominator <= 65535):
        sys.exit(f'unsupported frame rate {fr}')
    num, den = fr.numerator, fr.denominator
    shown = None; sent = None       # sent: the source picture as of each block's last send
    stats = {'repeat': 0, 'key': 0, 'delta': 0, 'blocks': 0}
    # records go to disk as they are made (constant memory); the header (frame count,
    # largest record) is filled in at the end, and the file only gets its name when done
    part = out + '.part'
    fo = open(part, 'wb'); fo.write(bytes(32))
    nrec = 0; maxrec = 0; total = 32
    def put(rec):
        nonlocal nrec, maxrec, total
        fo.write(struct.pack('<I', len(rec))); fo.write(rec)
        nrec += 1; maxrec = max(maxrec, len(rec)); total += 4 + len(rec)
    prev_proc = None
    dump = open(a.dump, 'wb') if a.dump else None
    if a.preview:
        prev_proc = subprocess.Popen(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24',
                                      '-s', f'{W * 2}x{H}', '-r', f'{num}/{den}', '-i', '-', '-c:v', 'libx264',
                                      '-crf', '12', '-pix_fmt', 'yuv420p', a.preview], stdin=subprocess.PIPE)
    src = frames(a.input, a.fps, a.frames, a.anchor, a.offset_x, a.offset_y, a.start, a.duration)
    for i, (cur, dx, dy, srcChg, enc) in enumerate(analysed_frames(src, a.quality, a.jobs)):
        if shown is None:
            c0, c1, idx, dec = enc
            shown = from_blocks(dec); sent = cur.copy()
            put(b'\x01' + pack_blocks(c0, c1, idx)); stats['key'] += 1
        else:
            base = shift(shown, dx, dy) if (dx or dy) else shown
            if dx or dy: sent = shift(sent, dx, dy)
            eBase = block_max(absdiff(cur, base))
            curB = to_blocks(cur)
            # tolerance follows brightness: the same error is far more visible on a dark
            # block (near black, +-10 is most of the value) than on a bright one
            lum = curB.mean(axis=(1, 2))
            tol = np.clip(a.quality * (lum + 32) / 160, 2, a.quality)
            # a block is a candidate once its source has drifted from what it was when the
            # block was last sent (slow fades add up), not only on a big frame-to-frame jump;
            # static video noise stays below the threshold
            drift = block_max(absdiff(cur, sent)) > np.maximum(3, 0.5 * tol)
            bad = (eBase > tol) & (drift | srcChg)
            stale_blk = None
            if dx or dy:   # pixels shifted in from outside are stale: always re-send them
                stale = np.zeros((H, W), bool)
                if dx > 0: stale[:, :dx] = True
                if dx < 0: stale[:, W + dx:] = True
                if dy > 0: stale[:dy, :] = True
                if dy < 0: stale[H + dy:, :] = True
                stale_blk = stale.reshape(BH, 4, BW, 4).any(axis=(1, 3)).reshape(-1)
                bad |= stale_blk
            blocks = to_blocks(base)
            payload = b''
            if bad.any():
                # the workers encoded the srcChg blocks; candidates outside it (stale edge
                # columns, slow drift) are encoded here
                pos = np.cumsum(srcChg) - 1
                cand = np.flatnonzero(bad)
                inChg = srcChg[cand]
                c0 = np.empty((len(cand), 3), np.uint8); c1 = np.empty((len(cand), 3), np.uint8)
                idx = np.empty((len(cand), 16), np.uint8); dec = np.empty((len(cand), 16, 3), np.uint8)
                if inChg.any():
                    k = pos[cand[inChg]]
                    c0[inChg], c1[inChg], idx[inChg], dec[inChg] = enc[0][k], enc[1][k], enc[2][k], enc[3][k]
                if (~inChg).any():
                    r = encode_blocks(curB[cand[~inChg]])
                    c0[~inChg], c1[~inChg], idx[~inChg], dec[~inChg] = r[0], r[1], r[2].astype(np.uint8), r[3]
                # re-send only blocks that a new block actually improves (a block that
                # can't get within `quality` would otherwise be re-sent every frame)
                eNew = (np.maximum(curB[cand], dec) - np.minimum(curB[cand], dec)).max(axis=(1, 2)).astype(np.int16)
                keep = eBase[cand] > eNew + np.maximum(1, 0.4 * tol[cand])
                if stale_blk is not None: keep |= stale_blk[cand]
                bad[:] = False; bad[cand[keep]] = True
                c0, c1, idx, dec = c0[keep], c1[keep], idx[keep], dec[keep]
                blocks[bad] = dec
                payload = pack_blocks(c0, c1, idx)
                sentB = to_blocks(sent); sentB[bad] = curB[bad]; sent = from_blocks(sentB)
            if not bad.any() and not (dx or dy):
                put(b'\x00'); stats['repeat'] += 1     # nothing changed
            else:
                shown = from_blocks(blocks)
                rl = encode_runs(bad)
                bm = np.packbits(bad, bitorder='little').tobytes()
                if len(rl) < len(bm): put(struct.pack('<Bbb', 3, dx, dy) + rl + payload)
                else:                 put(struct.pack('<Bbb', 2, dx, dy) + bm + payload)
                stats['delta'] += 1; stats['blocks'] += int(bad.sum())
        if prev_proc: prev_proc.stdin.write(np.concatenate([cur, shown], axis=1).tobytes())
        if dump: dump.write(shown.tobytes())
        if i % 100 == 0: print(f'frame {i}', file=sys.stderr)
    if prev_proc: prev_proc.stdin.close(); prev_proc.wait()
    fo.seek(0); fo.write(struct.pack('<4sHHHHIII8x', b'UAW1', W, H, num, den, nrec, maxrec, 32)); fo.close()
    os.replace(part, out)
    n = nrec
    print(f'{out}: {n} frames at {num}/{den} fps, {total / 1e6:.1f} MB '
          f'({total / n / 1024:.1f} KB/frame avg, max record {maxrec / 1024:.1f} KB, '
          f'{total / (n * den / num) / 1e6:.2f} MB/s while playing)')
    print(f'  key {stats["key"]}, repeat {stats["repeat"]}, delta {stats["delta"]}, '
          f'avg changed blocks per delta {stats["blocks"] / max(1, stats["delta"]):.0f} of {NBLK}')

if __name__ == '__main__':
    main()
