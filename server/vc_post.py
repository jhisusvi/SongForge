"""Repaso de la voz convertida (Seed-VC) para que suene limpia y al mismo nivel que la original.

1) misma duracion que la voz original (corta las colas que el modelo se inventa)
2) silencio donde la original esta en silencio (puerta suave con la envolvente de la original)
3) ecualiza hacia el tono de la original (sobre todo graves de mas), con correccion limitada
4) mismo volumen que la original y limitador suave (sin saturar)
Uso: python vc_post.py convertida.wav original.wav
"""
import sys

import numpy as np
import soundfile as sf
from scipy.signal import fftconvolve, firwin2


def mono(x):
    return x.mean(axis=1) if x.ndim > 1 else x


def envelope_db(m, sr, win=0.02):
    n = max(1, int(sr * win))
    e = np.sqrt(np.convolve(m * m, np.ones(n) / n, mode="same") + 1e-12)
    return 20 * np.log10(e + 1e-12)


def band_levels(m, sr, edges, mask=None):
    import numpy.fft as F
    nfft = 4096
    hop = nfft // 2
    acc = np.zeros(nfft // 2 + 1)
    cnt = 0
    win = np.hanning(nfft)
    for s in range(0, max(1, len(m) - nfft), hop):
        if mask is not None and not mask[min(len(mask) - 1, s + nfft // 2)]:
            continue
        acc += np.abs(F.rfft(m[s:s + nfft] * win)) ** 2
        cnt += 1
    acc /= max(1, cnt)
    f = np.fft.rfftfreq(nfft, 1.0 / sr)
    out = []
    for lo, hi in zip(edges[:-1], edges[1:]):
        sel = acc[(f >= lo) & (f < hi)]
        if sel.size == 0:
            sel = acc[np.argmin(np.abs(f - np.sqrt(lo * hi))):][:1]
        out.append(10 * np.log10(sel.mean() + 1e-20))
    return np.array(out)


def main():
    out_path, src_path = sys.argv[1], sys.argv[2]
    y, sr = sf.read(out_path, dtype="float64", always_2d=True)
    s, ssr = sf.read(src_path, dtype="float64", always_2d=True)
    if ssr != sr:
        import librosa
        s = np.stack([librosa.resample(s[:, c], orig_sr=ssr, target_sr=sr) for c in range(s.shape[1])], axis=1)
    ys, ss = mono(y), mono(s)

    # 1) misma duracion
    n = len(ss)
    if len(y) > n:
        y = y[:n]
    elif len(y) < n:
        y = np.pad(y, ((0, n - len(y)), (0, 0)))
    ys = mono(y)

    # 2) puerta con la envolvente de la original
    env = envelope_db(ss, sr)
    top = np.percentile(env, 99)
    active = env > top - 45
    g = np.clip((env - (top - 55)) / 10.0, 0.0, 1.0)        # de -55 a -45 dB bajo el maximo: entra suave
    k = max(1, int(sr * 0.03))
    g = np.convolve(g, np.ones(k) / k, mode="same")
    y *= g[:, None]
    ys = mono(y)

    # 3) ecualizar hacia la original (bandas de 1/3 de octava, correccion al 70% y como mucho +-9 dB)
    edges = 40.0 * 2 ** (np.arange(0, 28) / 3.0)
    edges = edges[edges < sr * 0.45]
    lo = band_levels(ss, sr, edges, active)
    lc = band_levels(ys, sr, edges, active)
    diff = np.clip((lo - lc) * 0.7, -9.0, 9.0)
    diff = np.convolve(np.pad(diff, 1, mode="edge"), np.ones(3) / 3, mode="valid")   # suave
    centres = np.sqrt(edges[:-1] * edges[1:])
    freqs = np.concatenate([[0.0], centres, [sr / 2]])
    gains = 10 ** (np.concatenate([[diff[0]], diff, [diff[-1]]]) / 20.0)
    fir = firwin2(2047, freqs / (sr / 2), gains)
    y = np.stack([fftconvolve(y[:, c], fir, mode="same") for c in range(y.shape[1])], axis=1)

    # 4) mismo volumen que la original en las partes con voz y limitador suave
    def rms(m, msk):
        v = m[msk] if msk.any() else m
        return np.sqrt(np.mean(v * v) + 1e-12)
    y *= rms(ss, active) / rms(mono(y), active)
    ceiling = 0.89
    over = np.abs(y) > ceiling * 0.8
    if over.any():
        knee = ceiling * 0.8
        a = np.abs(y)
        y = np.where(a > knee, np.sign(y) * (knee + (ceiling - knee) * np.tanh((a - knee) / (ceiling - knee))), y)
    sf.write(out_path, y.astype(np.float32), sr, subtype="PCM_16")
    print("OK repaso", round(len(y) / sr, 1), "s, eq", np.round(diff[:6], 1).tolist(), "...", flush=True)


if __name__ == "__main__":
    main()
