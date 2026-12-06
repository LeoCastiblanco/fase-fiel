import sys, numpy as np, soundfile as sf, pyworld as pw
from scipy.ndimage import gaussian_filter1d, uniform_filter1d
src, t0, t1, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
x, sr = sf.read(src, dtype='float64'); x = x.mean(1) if x.ndim > 1 else x
x = x[int(t0*sr):int(t1*sr)]; x = x / (np.abs(x).max()+1e-9) * 0.7
FP = 5.0
f0, t = pw.harvest(x, sr, frame_period=FP, f0_floor=70, f0_ceil=900)
sp = pw.cheaptrick(x, f0, t, sr); ap = pw.d4c(x, f0, t, sr)
N = len(f0); fps = 1000/FP
# energy per frame
hop = int(sr*FP/1000)
e = np.array([np.sqrt(np.mean(x[i*hop:i*hop+hop*2]**2)+1e-12) for i in range(N)])
edb = 20*np.log10(e); ref = np.percentile(edb[f0 > 0], 90) if (f0>0).any() else edb.max()
voiced = f0 > 0
# syllable anchors: voiced-run starts + energy-dip splits inside long runs
anchors = [0]
runs = []
i = 0
while i < N:
    if voiced[i]:
        j = i
        while j < N and voiced[j]: j += 1
        runs.append((i, j)); i = j
    else: i += 1
sm = gaussian_filter1d(edb, 3)
notes = []
for a, b in runs:
    cuts = [a]
    for k in range(a+20, b-20):
        if sm[k] < sm[k-1] and sm[k] <= sm[k+1] and sm[max(a,k-15):k].max()-sm[k] > 4 and sm[k:k+15].max()-sm[k] > 4:
            if k - cuts[-1] > 20: cuts.append(k)
    cuts.append(b)
    for c0, c1 in zip(cuts[:-1], cuts[1:]): notes.append((c0, c1))
# ---- breath detection: unvoiced runs >= 100 ms, not too loud, darker than S (centroid < 4.5 kHz)
fr_hz = np.arange(sp.shape[1]) * sr / (2*(sp.shape[1]-1))
cent = (sp*fr_hz).sum(1)/(sp.sum(1)+1e-20)
breath = np.zeros(N, bool); i = 0
while i < N:
    if not voiced[i] and edb[i] > ref-50:
        j = i
        while j < N and not voiced[j] and edb[j] > ref-50: j += 1
        seg = slice(i, j)
        if (j-i)*FP >= 100 and np.median(cent[seg]) < 4500 and edb[seg].max() < ref-6: breath[seg] = True
        i = j
    else: i += 1
print('breath frames', breath.sum(), 'segments', np.sum(np.diff(breath.astype(int))==1))
# ---- shared plan for the pair: base timing + L/R split, shared level
plan = np.random.default_rng(5)
tL = np.zeros(N); tR = np.zeros(N); gS = np.zeros(N); prev_end = 0; prev = 0.0
for a_, b_ in notes:
    base = plan.uniform(10, 30) * plan.choice([-1, 1])
    if abs(base - prev) > 40: base = -base
    d = plan.uniform(6, 16) * plan.choice([-1, 1])        # L/R gap, alternating who leads
    mid = (prev_end + a_)//2
    tL[mid:] = (base + d/2)/FP; tR[mid:] = (base - d/2)/FP
    gS[a_:b_] = plan.uniform(-1.5, 1.5)
    prev_end, prev = b_, base
def make_double(seed, formant, target, gshared):
    rng = np.random.default_rng(seed)
    lim = np.where(voiced, 0.15, 0.5)
    def clampf(tg):
        o = np.zeros(N); o[0] = tg[0]
        for n in range(1, N): o[n] = o[n-1] + np.clip(tg[n]-o[n-1], -lim[n], lim[n])
        return o
    offs = 0.5*(clampf(target) + clampf(target[::-1])[::-1])
    offs = gaussian_filter1d(offs, 2)
    src_idx = np.arange(N) - offs                             # output frame n reads src frame
    src_idx = np.maximum.accumulate(np.clip(src_idx, 0, N-1))  # monotonic
    print("offset ms voiced |mean| p90", (np.abs(offs[voiced])*FP).mean().round(1), np.percentile(np.abs(offs[voiced])*FP,90).round(1)); d=np.diff(src_idx); print("slope p1 p50 p99 min max", np.percentile(d,[1,50,99]).round(2), d.min().round(2), d.max().round(2), "voiced p1 p99", np.percentile(d[voiced[1:]],[1,99]).round(2))
    def warp(arr):
        i0 = np.floor(src_idx).astype(int); i1 = np.minimum(i0+1, N-1); w = (src_idx-i0)
        if arr.ndim == 1: return arr[i0]*(1-w)+arr[i1]*w
        return arr[i0]*(1-w)[:,None]+arr[i1]*w[:,None]
    # --- pitch: per note offset, vibrato scaling, slow drift, onset scoop
    f2 = f0.copy()
    lf = np.where(voiced, np.log2(np.maximum(f0, 1)), 0.0)
    for a, b in notes:
        seg = lf[a:b]
        if len(seg) < 4: continue
        slow = uniform_filter1d(seg, size=min(len(seg), 40), mode='nearest')
        vib = seg - slow
        cents = rng.normal(0, 9) + np.cumsum(rng.normal(0, 0.6, len(seg)))
        cents -= np.linspace(0, cents[-1]-cents[0], len(seg)) * 0.5
        scoop = np.zeros(len(seg)); L = min(len(seg), int(rng.uniform(8, 20)))
        scoop[:L] = rng.uniform(-25, 10) * np.linspace(1, 0, L)**2
        new = slow + vib*rng.uniform(0.6, 1.25) + (cents+scoop)/1200
        f2[a:b] = 2**new
    f2[~voiced] = 0
    # --- level: per syllable +-1.5 dB, lower s / breaths
    g = gshared.copy()
    for a, b in notes: g[a:b] += rng.uniform(-0.3, 0.3)
    unv_loud = (~voiced) & (edb > ref - 30) & ~breath
    g[unv_loud] -= 7.0
    g = gaussian_filter1d(g, 4)
    g = np.minimum(g, gaussian_filter1d(np.where(breath, -80.0, 0.0), 3))   # remove breaths
    # --- formant: warp spectral envelope frequency axis
    nb = sp.shape[1]; fr = np.arange(nb)
    sp2 = np.array([np.interp(fr / formant, fr, row) for row in sp])
    F = warp(f2); S = warp(sp2); A = warp(ap); G = warp(g)
    F[warp((f2 > 0).astype(float)) < 0.5] = 0
    S = S * (10**(G/10))[:, None]                              # power spectrum
    y = pw.synthesize(F, np.ascontiguousarray(S), np.ascontiguousarray(A), sr, FP)
    return y[:len(x)]
yl = make_double(11, 1.012, tL, gS); yr = make_double(29, 0.988, tR, gS)
# loudness balance: per ~150 ms window match L and R to their mean (max +-3 dB)
def env(y):
    return np.sqrt(gaussian_filter1d(y**2, sr*0.06)+1e-10)
Ln = min(len(yl), len(yr)); yl, yr = yl[:Ln], yr[:Ln]
el, er = env(yl), env(yr); em = np.sqrt(el*er)
yl = yl*np.clip(em/el, 0.7, 1.41); yr = yr*np.clip(em/er, 0.7, 1.41)
L = min(len(x), len(yl), len(yr)); x, yl, yr = x[:L], yl[:L], yr[:L]
c = np.corrcoef(yl, yr)[0,1]; cx = np.corrcoef(x, yl)[0,1]
print('notes', len(notes), 'corr L/R %.3f corr lead/L %.3f' % (c, cx))
import os; os.makedirs(out, exist_ok=True)
def w(n, d): sf.write(os.path.join(out, n), d, sr, subtype='PCM_24')
dg = 10**(-5/20)
w('1-voz-original.wav', np.stack([x, x], 1))
w('2-doble-izquierdo-solo.wav', np.stack([yl, yl], 1))
w('3-doble-derecho-solo.wav', np.stack([yr, yr], 1))
mix = np.stack([x + yl*dg*1.4, x + yr*dg*1.4], 1) * 0.6
w('4-solo-dobles-L-y-R.wav', np.stack([yl, yr], 1)*0.8)
w('5-original-L-doble-R.wav', np.stack([x, yr], 1)*0.8)
w('6-solo-dobles-en-mono.wav', np.stack([(yl+yr)*0.5]*2, 1))
