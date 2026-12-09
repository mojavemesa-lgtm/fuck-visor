#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Derived from Twotoz/triversity (https://github.com/Twotoz/triversity, fpga/model/mrc_model.py), GPL-3.0-only: MRC envelope-moment weights and leaky phase tracker. This file is therefore GPL-3.0-only. Parked experiment (too slow on the radio-side processor); see notes/combine-1208.md.
"""Two-chain combining prototype (host). Data: raw s2_usb3_ctl iq captures, int16 [I0,Q0,I1,Q1] per pair, 15.36 MS/s.
Methods: chain A, chain B, selection per window / per line (by envelope flatness), EGC and MRC (phase-aligned
sum before FM demod). Picture metric here: line-repeat SNR of the demodulated video (colour bars repeat every 2 lines)."""
import numpy as np, os
FS = 15.36e6
def load(f):
    w = np.fromfile(f, '<i2').astype(np.float64).reshape(-1, 4)
    w -= w.mean(0)
    return w[:, 0] + 1j * w[:, 1], w[:, 2] + 1j * w[:, 3]
def iqfix(z):
    """blind IQ balance: make Q orthogonal to I and of equal power (Gram-Schmidt)."""
    i, q = z.real.copy(), z.imag.copy()
    q = q - (q @ i) / (i @ i) * i
    q *= np.sqrt((i @ i) / (q @ q))
    return i + 1j * q
def fmdemod(z):
    d = np.angle(z[1:] * z[:-1].conj())
    return np.concatenate([[0.0], d])
def lp(x, k=5):
    return np.convolve(x, np.ones(k) / k, 'same')
def line_period(v):
    """samples per line from the autocorrelation peak near 2 lines (NTSC 976.2*2)."""
    v = v - v.mean(); n = len(v)
    best = None
    for L in np.arange(1940, 1966):
        c = (v[:-L] @ v[L:]) / (n - L)
        if best is None or c > best[0]: best = (c, L)
    return best[1]
def snr_db(v, L2=None):
    """line-repeat SNR: video repeats every 2 lines (NTSC chroma phase); noise = half the power of v[n]-v[n+L2]."""
    v = lp(v)
    if L2 is None: L2 = line_period(v)
    # fractional alignment around integer L2
    best = -1e9
    for fr in np.linspace(-0.5, 0.5, 5):
        L = L2 + fr; i0 = int(np.floor(L)); a = L - i0
        sh = (1 - a) * v[i0:-1] + a * v[i0 + 1:]
        d = v[:len(sh)] - sh
        noise = (d @ d) / len(d) / 2
        sig = v[:len(sh)].var() - noise
        best = max(best, 10 * np.log10(max(sig, 1e-12) / noise))
    return best, L2
def clicks(v, thr=1.6):
    """FM clicks: count of demod samples with |dphi| > thr rad (2pi slips show as ~pi spikes)."""
    return int((np.abs(v) > thr).sum())
def spikes(v, thr=2.0):
    """TRUE FM clicks (2pi slips): samples that jump > thr rad off their neighbours' trend, |d[n] - (d[n-2]+d[n+2])/2|.
    The old clicks() (|dphi| > 1.6) mostly counts sync-tip deviation peaks (~-1.5 rad/sample on the ESP signal), not
    slips: on the strong 0x0c capture clicks() gives ANT2 16 / ANT3 184 per window while spikes() gives 0 / 0.
    Cheap on the M7 (1 add, 1 shift, 1 compare per pair)."""
    t = np.abs(v[2:-2] - 0.5 * (v[:-4] + v[4:])) > thr
    return int((t[1:] & ~t[:-1]).sum() + t[0])       # count runs, not samples
def spk_mask(v, thr=2.0):
    m = np.zeros(len(v), bool); m[2:-2] = np.abs(v[2:-2] - 0.5 * (v[:-4] + v[4:])) > thr; return m
def align(a, b):
    c = (a * b.conj()).sum(); return c / abs(c)
def egc(a, b):
    """equal gain: both chains phase-aligned to A and normalised to the same rms, then added."""
    ra, rb = np.sqrt((abs(a)**2).mean()), np.sqrt((abs(b)**2).mean())
    return a / ra + b * align(a, b) / rb
def noise_est(z):
    """per-chain noise power estimate: power of the envelope fluctuation (FM = constant envelope)."""
    e = abs(z); return e.var(), (e**2).mean()
def mrc_envvar(a, b):
    """OLD (combine-1208 table, 124 clicks): w = 1/var(|z|). BUG: on these chains the envelope ripple is multipath/filter
    AM that scales with signal power, so var(|z|) ~ P and the weights come out ~1/P: ANT3 (11 dB weaker) got ~3x the
    signal share of ANT2 (diag2.py). Kept only to reproduce the old row."""
    na, pa = noise_est(a); nb, pb = noise_est(b)
    return a / na + b * align(a, b) / nb
# ---- fixed combiners (2026-12-09, research/combine/mrc-fix-1209.md) ----
from scipy.signal import lfilter
def leak(x, sh):
    """Twotoz-style leaky integrator acc += x - acc>>sh, normalised to a mean (float)."""
    k = 2.0 ** -sh; return lfilter([k], [1, -(1 - k)], x)
def m2m4(z, sh=6, blk=128, amax=31 / 32):
    """envelope moments (Adapted from Twotoz/triversity fpga/model/mrc_model.py, GPL-3): per block of blk pairs,
    r = E[p^2]/E[p]^2 from 2^sh-sample leaky means; S = m2*sqrt(2-r) (constant-envelope carrier), N = m2 - S.
    Returns per-pair S, N (held over the block, applied one block late like the RTL)."""
    p = abs(z)**2; m2 = leak(p, sh); m4 = leak(p * p, sh)
    idx = np.arange(blk - 1, len(z), blk); r = np.clip(m4[idx] / m2[idx]**2, 1.0, 2.0)
    a = np.minimum(np.sqrt(2 - r), amax)               # Twotoz SNR clamp: 31/32 = 15 dB
    S = a * m2[idx]; N = (1 - a) * m2[idx]
    S = np.concatenate([[S[0]], S])[:-1]; N = np.concatenate([[N[0]], N])[:-1]   # one block late
    rep = lambda v: np.repeat(v, blk)[:len(z)] if len(v) * blk >= len(z) else np.concatenate([np.repeat(v, blk), np.full(len(z) - len(v) * blk, v[-1])])
    return rep(S), rep(N)
def track(a, b, sh=7):
    """cross-product phase tracker (Twotoz): unit rotation that aligns b to a, leaky tau 2^sh pairs."""
    x = leak(a * b.conj(), sh); return x / np.maximum(abs(x), 1e-9)
def eq_fir(a, b, K=3):
    """LS FIR (2K+1 taps) that maps b onto a over the window: fixes delay AND the different frequency response
    (multipath / filters) of the two chains. Returns b filtered."""
    n = len(a); X = np.stack([b[K + k:n - K + k] for k in range(-K, K + 1)], 1)
    h, *_ = np.linalg.lstsq(X, a[K:n - K], rcond=None)
    return np.convolve(b, h[::-1], 'same')
def mrc(a, b, eq=0, gate=None, sh=7):
    """fixed MRC: Twotoz weights w_k = sqrt(S_k)/N_k on the raw chain (signal part -> S_k/N_k), tracked phase.
    eq=K: first equalise b to a with a (2K+1)-tap LS FIR. gate=g: drop b in blocks where its S/N < g * A's S/N."""
    if eq: b = eq_fir(a, b, eq)
    Sa, Na = m2m4(a); Sb, Nb = m2m4(b)
    wa = np.sqrt(Sa) / Na; wb = np.sqrt(Sb) / Nb
    if gate is not None: wb = np.where(Sb / Nb >= gate * Sa / Na, wb, 0.0)
    return wa * a + wb * b * track(a, b, sh)
def mrc_scalar(a, b, eq=0):
    """block-free MRC: one phase + one weight per window (to test block length / phase noise)."""
    if eq: b = eq_fir(a, b, eq)
    Sa, Na = m2m4(a, blk=len(a)); Sb, Nb = m2m4(b, blk=len(b))
    return np.sqrt(Sa[0]) / Na[0] * a + np.sqrt(Sb[0]) / Nb[0] * b * align(a, b)
def sel_click(a, b, L=976, thr=2.0):
    """per-block selection with a click gate: in each block take the chain with fewer discriminator clicks
    (ties -> A, the default chain); b phase/gain aligned so the seam is smooth. Costs a 2nd discriminator."""
    b2 = b * track(a, b) * np.sqrt((abs(a)**2).mean() / (abs(b)**2).mean())
    ca = spk_mask(fmdemod(a), thr); cb = spk_mask(fmdemod(b2), thr)
    out = a.copy()
    for s in range(0, len(a), L):
        if cb[s:s+L].sum() < ca[s:s+L].sum(): out[s:s+L] = b2[s:s+L]
    return out
def mrc_clickgate(a, b, L=976, thr=2.0, **kw):
    """gated MRC: per block use MRC only where it has fewer clicks than A alone (else A). 2 discriminators."""
    m = mrc(a, b, **kw); m = m * np.sqrt((abs(a)**2).mean() / (abs(m)**2).mean())
    ca = spk_mask(fmdemod(a), thr); cm = spk_mask(fmdemod(m), thr)
    out = a.copy()
    for s in range(0, len(a), L):
        if cm[s:s+L].sum() < ca[s:s+L].sum(): out[s:s+L] = m[s:s+L]
    return out
def sel_line(a, b, L=976):
    """per-line selection by envelope flatness (lower std/mean of |z| wins); phase-aligned so the seam is smooth."""
    b2 = b * align(a, b) * np.sqrt((abs(a)**2).mean() / (abs(b)**2).mean())
    out = a.copy(); nsel = 0
    for s in range(0, len(a), L):
        ea, eb = abs(a[s:s+L]), abs(b2[s:s+L])
        if eb.std() / eb.mean() < ea.std() / ea.mean(): out[s:s+L] = b2[s:s+L]; nsel += 1
    return out, nsel
def sync_lines(v, L=976.2, tol=25):
    """find H-sync falling edges (sub-sample) in lowpassed demod v; return list of edge positions that sit ~1 line apart."""
    lo, hi = np.percentile(v, 2), np.percentile(v, 60)
    thr = lo + 0.5 * (hi - lo)
    idx = np.nonzero((v[:-1] >= thr) & (v[1:] < thr))[0]
    e = idx + (v[idx] - thr) / (v[idx] - v[idx + 1])
    good = [x for k, x in enumerate(e) if any(abs(abs(x - y) - L) < tol for y in e[max(0, k-3):k+4])]
    return np.array(good), thr
def aligned_snr(v, L=976.2, nmin=4):
    """picture SNR robust to line timing jitter: lines cut at their own sync edge (linear interp), reference = median line,
    noise = residual power; also returns sync score = good edges / expected lines (x100, cap 100)."""
    v = lp(v); e, thr = sync_lines(v, L)
    exp = len(v) / L
    sc = min(100.0, 100.0 * len(e) / exp)
    if len(e) < nmin: return -20.0, sc, len(e)
    W = int(L) - 20; t = np.arange(W)
    rows = []
    for x in e:
        if x + W + 1 < len(v): rows.append(np.interp(x + t, np.arange(len(v)), v))
    R = np.array(rows); ref = np.median(R, 0)
    res = R - ref; noise = (res**2).mean(); sig = ref.var()
    return 10 * np.log10(sig / noise), sc, len(e)
def sel_m2m4(a, b, L=976):
    """per-block selection by the Twotoz envelope S/N (no demod needed; ~7 cycles/pair/chain on the M7)."""
    b2 = b * track(a, b) * np.sqrt((abs(a)**2).mean() / (abs(b)**2).mean())
    Sa, Na = m2m4(a, blk=L); Sb, Nb = m2m4(b, blk=L)
    out = a.copy()
    for s in range(0, len(a), L):
        if Sb[s] / Nb[s] > Sa[s] / Na[s]: out[s:s+L] = b2[s:s+L]
    return out
