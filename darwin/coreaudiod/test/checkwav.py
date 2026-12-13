#!/usr/bin/env python3
"""Check that a recording of the sound card holds the tone of test/sine.c: checkwav.py FILE.wav [HZ [SKIP_BYTES]]
Works on the file QEMU writes with -audiodev wav (also while it still runs: the data is read to the end of the file, the sizes of the header are not trusted).  SKIP_BYTES: the size of the file before the run to check."""
import math
import struct
import sys


def main():
    path, hz = sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 440.0
    data = open(path, 'rb').read()
    if data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        sys.exit('not a wav file')
    off, rate, channels, bits = 12, 0, 0, 0
    while off + 8 <= len(data):
        tag, size = data[off:off + 4], struct.unpack_from('<I', data, off + 4)[0]
        if tag == b'fmt ':
            channels, rate = struct.unpack_from('<HI', data, off + 10)
            bits = struct.unpack_from('<H', data, off + 22)[0]
        if tag == b'data':
            break
        off += 8 + size + (size & 1)
    skip = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    start = off + 8
    if skip > start:
        start += (skip - start) // 4 * 4
    pcm = data[start:]
    if bits != 16 or not rate:
        sys.exit(f'unexpected format: {rate} Hz, {channels} channels, {bits} bits')
    n = len(pcm) // (2 * channels)
    left = struct.unpack(f'<{n * channels}h', pcm[:n * channels * 2])[::channels]
    loud = [i for i, s in enumerate(left) if abs(s) > 1000]
    if not loud:
        sys.exit(f'FAIL: silence ({n} frames at {rate} Hz)')
    tone = left[loud[0]:loud[-1] + 1]
    crossings = sum(1 for a, b in zip(tone, tone[1:]) if a < 0 <= b)
    freq = crossings * rate / len(tone)
    peak = max(tone)
    # silent gaps inside the tone: runs of at least 4 exact zeros (a sine has none)
    gaps, run, gap_frames = 0, 0, 0
    for s in tone:
        if s == 0:
            run += 1
        else:
            if run >= 4:
                gaps, gap_frames = gaps + 1, gap_frames + run
            run = 0
    # purity: share of the energy at HZ, over windows of 4096 frames (Goertzel)
    purity = []
    for start in range(0, len(tone) - 4096, 4096):
        w = tone[start:start + 4096]
        c = 2 * math.cos(2 * math.pi * hz / rate)
        q1 = q2 = 0.0
        for s in w:
            q1, q2 = c * q1 - q2 + s, q1
        power = q1 * q1 + q2 * q2 - c * q1 * q2
        energy = sum(s * s for s in w)
        purity.append(2 * power / (len(w) * energy) if energy else 0)
    median = sorted(purity)[len(purity) // 2] if purity else 0
    print(f'rate {rate} channels {channels} tone {len(tone) / rate:.3f} s peak {peak} frequency {freq:.1f} Hz '
          f'gaps {gaps} ({gap_frames} frames) purity {median:.3f}')
    if abs(freq - hz) > hz * 0.05 or median < 0.7:
        sys.exit('FAIL: not the tone')
    print('PASS')


if __name__ == '__main__':
    main()
