"""Per-second level summary of a 48 kHz stereo 16-bit WAV (header may be unfinalised).
usage: wavstat.py file.wav [window_seconds]"""
import sys, array, math

path = sys.argv[1]
win = float(sys.argv[2]) if len(sys.argv) > 2 else 1.0
data = open(path, 'rb').read()
i = data.find(b'data')
pcm = data[i + 8:] if i >= 0 else data[44:]
pcm = pcm[:len(pcm) // 4 * 4]
a = array.array('h'); a.frombytes(pcm)
n = len(a) // 2
step = int(48000 * win)
print(f'{n / 48000:.1f} s, {n} frames')
line = []
for s in range(0, n, step):
    seg = a[2 * s:2 * (s + step)]
    if not seg:
        break
    rms = math.sqrt(sum(x * x for x in seg) / len(seg))
    peak = max(abs(x) for x in seg)
    # runs of exact zero (holes) of at least 32 frames
    holes = 0; run = 0
    for k in range(0, len(seg), 2):
        if seg[k] == 0 and seg[k + 1] == 0:
            run += 1
        else:
            if run >= 32: holes += run
            run = 0
    if run >= 32: holes += run
    clip = sum(1 for x in seg if abs(x) >= 32767)
    line.append(f'{s / 48000:6.1f}s rms {rms:7.1f} peak {peak:5d} zero {holes * 100 // (len(seg) // 2):3d}% clip {clip}')
print('\n'.join(line))
