"""Zero-run (hole) length histogram for a window of a 48 kHz stereo WAV.
usage: wavholes.py file.wav t0 t1"""
import sys, array
from collections import Counter
path, t0, t1 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
data = open(path, 'rb').read()
i = data.find(b'data')
pcm = data[i + 8:]
pcm = pcm[:len(pcm) // 4 * 4]
a = array.array('h'); a.frombytes(pcm)
s0, s1 = int(t0 * 48000), min(int(t1 * 48000), len(a) // 2)
runs = []; run = 0; start = 0
for k in range(s0, s1):
    if a[2 * k] == 0 and a[2 * k + 1] == 0:
        if run == 0: start = k
        run += 1
    else:
        if run >= 16: runs.append((start, run))
        run = 0
if run >= 16: runs.append((start, run))
c = Counter()
for _, r in runs:
    b = 32 if r < 48 else 64 if r < 100 else 256 if r < 400 else 1024 if r < 2000 else 4800 if r < 9600 else 99999
    c[b] += 1
print('holes:', len(runs), 'total ms', sum(r for _, r in runs) / 48.0)
print('by size bucket (samples):', dict(sorted(c.items())))
print('first 25 (t, ms, gap since prev hole end ms):')
prev = None
for s, r in runs[:25]:
    print(f'  {s / 48000:8.3f}s {r / 48.0:7.1f} ms  {"" if prev is None else f"{(s - prev) / 48.0:7.1f}"}')
    prev = s + r
