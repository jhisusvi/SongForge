"""Pillo Canta: construye una voz guia cantada a partir de notas + silabas.

Cada silaba llega como un wav hablado (texto a voz). Con WORLD (pyworld) se separa
en consonante de entrada / vocal / consonante final, la vocal se estira hasta la
duracion de la nota y se le pone la melodia (con transiciones y vibrato).
Despues el servidor pasa esta guia por Seed-VC con la voz elegida.

Uso: python sing_guide.py peticion.json
"""
import json
import sys

import numpy as np
import pyworld as pw
import soundfile as sf

FS = 44100
FP = 5.0              # ms por frame
FPS = FP / 1000.0
F0_FLOOR = 60.0


def load(path):
    x, sr = sf.read(path, dtype="float64", always_2d=True)
    x = x.mean(axis=1)
    if sr != FS:
        import librosa
        x = librosa.resample(x, orig_sr=sr, target_sr=FS)
    import librosa
    x, _ = librosa.effects.trim(x, top_db=38, frame_length=1024, hop_length=128)
    if len(x) < FS * 0.05:
        x = np.pad(x, (0, int(FS * 0.05) - len(x)))
    peak = np.max(np.abs(x)) or 1.0
    return np.ascontiguousarray(x / peak * 0.7)


FFT = pw.get_cheaptrick_fft_size(FS, F0_FLOOR)


def analyze(x):
    f0, t = pw.harvest(x, FS, f0_floor=F0_FLOOR, f0_ceil=700.0, frame_period=FP)
    sp = pw.cheaptrick(x, f0, t, FS, f0_floor=F0_FLOOR, fft_size=FFT)
    ap = pw.d4c(x, f0, t, FS, fft_size=FFT)
    # quita "voces" sueltas de 1-3 frames (errores tipicos del detector)
    v = f0 > 0
    i, n = 0, len(v)
    while i < n:
        if v[i]:
            j = i
            while j < n and v[j]:
                j += 1
            if j - i < 4:
                f0[i:j] = 0
            i = j
        else:
            i += 1
    return f0, sp, ap


def segment(f0, sp):
    """(inicio vocal, fin vocal) en frames."""
    voiced = np.where(f0 > 0)[0]
    n = len(f0)
    if len(voiced) == 0:          # sin tono (p. ej. susurro): toma la zona con mas energia
        e = sp.sum(axis=1)
        hot = np.where(e > e.max() * 0.15)[0]
        return (int(hot[0]), int(hot[-1]) + 1) if len(hot) else (0, n)
    return int(voiced[0]), int(voiced[-1]) + 1


def frames_interp(arr, idx):
    """Interpola filas (en dominio logaritmico) en posiciones fraccionarias."""
    idx = np.clip(idx, 0, len(arr) - 1)
    i0 = np.floor(idx).astype(int)
    i1 = np.minimum(i0 + 1, len(arr) - 1)
    w = (idx - i0)[:, None]
    la = np.log(np.maximum(arr, 1e-16))
    return np.exp(la[i0] * (1 - w) + la[i1] * w)


def stretch_map(nv, nt):
    """Indices de origen (0..nv) para nt frames: cabeza y cola a velocidad natural, el centro estirado."""
    if nt <= 0:
        return np.zeros(0)
    if nt <= nv:
        return np.linspace(0, nv - 1, nt)
    head = int(min(nv * 0.4, 18))
    tail = int(min(nv * 0.2, 8))
    mid_t = nt - head - tail
    mid = np.linspace(head, max(head, nv - 1 - tail), mid_t) if mid_t > 0 else np.zeros(0)
    return np.concatenate([np.arange(head, dtype=float), mid, np.arange(nv - tail, nv, dtype=float)])


def midi_hz(m):
    return 440.0 * 2.0 ** ((m - 69.0) / 12.0)


def build(req):
    bpm = float(req.get("bpm", 95.0))
    spb = 60.0 / max(30.0, bpm)
    st = req.get("style", {})
    soft = float(st.get("soft", 0.0))
    urban = float(st.get("urban", 0.0))
    power = float(st.get("power", 0.0))
    whisper = float(st.get("whisper", 0.0))
    cents = float(st.get("cents", 0.0))           # -50..50
    bright = float(st.get("bright", 0.0))         # -1..1
    diction = float(st.get("diction", 0.5))       # 0..1
    gender = float(st.get("gender", 0.5))         # 0..1 (0.5 = natural)

    notes = sorted(req["notes"], key=lambda n: n["start"])
    if not notes:
        raise ValueError("no hay notas")
    end_sec = max((n["start"] + n["len"]) * spb for n in notes) + 0.6
    total = int(np.ceil(end_sec / FPS)) + 2

    bins = FFT // 2 + 1
    SP = np.full((total, bins), 1e-12)
    AP = np.ones((total, bins))
    F0 = np.zeros(total)
    G = np.zeros(total)          # ganancia por frame
    PITCH = np.zeros(total)      # nota MIDI objetivo por frame (0 = nada)
    CURVE = np.zeros(total)      # tono final (MIDI con decimales) por frame
    VIB = np.zeros(total)        # vibrato por frame (se dosifica con la curva "vibrato")

    cache = {}
    prev = None                  # (frame final, midi, ultima fila sp, ultima fila ap)
    rng = np.random.default_rng(3)

    for k, n in enumerate(notes):
        s_f = int(round(n["start"] * spb / FPS))
        e_f = max(s_f + 2, int(round((n["start"] + n["len"]) * spb / FPS)))
        midi = float(n["pitch"])
        glide = float(n.get("glide", 0.5))
        tension = float(n.get("tension", 0.5))
        lyric = (n.get("lyric") or "").strip()
        wav = n.get("wav") or ""

        if lyric in ("-", "+", "") or not wav:
            # melisma: sigue la vocal de la nota anterior
            if prev is None:
                continue
            SP[s_f:e_f] = prev[2]
            AP[s_f:e_f] = prev[3]
            F0[s_f:e_f] = 1.0
            G[s_f:e_f] = 1.0
            PITCH[s_f:e_f] = midi
            tt = np.arange(e_f - s_f) * FPS
            gl = 0.05 + 0.16 * glide
            a = np.clip(tt / gl, 0, 1)
            CURVE[s_f:e_f] = prev[1] + (midi - prev[1]) * a * a * (3 - 2 * a)
            prev = (e_f, midi, prev[2], prev[3])
            continue

        if wav not in cache:
            x = load(wav)
            cache[wav] = analyze(x)
        f0s, sps, aps = cache[wav]
        v0, v1 = segment(f0s, sps)
        n_src = len(f0s)

        # consonante de entrada: antes del tiempo de la nota (como un cantante real)
        max_on = int((0.06 + 0.12 * diction) / FPS)
        on_len = min(v0, max_on)
        on_src = np.arange(v0 - on_len, v0)
        on_t0 = max(0, s_f - on_len)
        on_src = on_src[len(on_src) - (s_f - on_t0):] if s_f - on_t0 < len(on_src) else on_src
        # consonante final
        cd_len = min(n_src - v1, int(0.12 / FPS), (e_f - s_f) // 3)
        vt = e_f - s_f - cd_len
        vmap = stretch_map(v1 - v0, vt) + v0

        def put(t0, src_idx, voiced_mask):
            t1 = t0 + len(src_idx)
            if len(src_idx) == 0:
                return
            SP[t0:t1] = frames_interp(sps, src_idx)
            AP[t0:t1] = frames_interp(aps, src_idx)
            F0[t0:t1] = voiced_mask.astype(float)
            G[t0:t1] = 1.0
            PITCH[t0:t1] = midi

        if len(on_src):
            put(s_f - len(on_src), on_src.astype(float), f0s[on_src] > 0)
        put(s_f, vmap, np.ones(len(vmap), bool))
        if cd_len > 0:
            cidx = np.arange(v1, v1 + cd_len).astype(float)
            put(s_f + vt, cidx, f0s[v1:v1 + cd_len] > 0)

        # curva de tono de esta nota
        t_frames = np.arange(s_f - len(on_src), e_f)
        tt = (t_frames - s_f) * FPS                  # segundos desde el inicio de la nota
        curve = np.full(len(t_frames), midi)
        if prev is not None and s_f - prev[0] < int(0.25 / FPS):
            gl = 0.05 + 0.16 * glide
            a = np.clip((tt + gl * 0.3) / gl, 0, 1)
            sm = a * a * (3 - 2 * a)
            curve = prev[1] + (midi - prev[1]) * sm
            over = 0.12 * tension * np.sign(midi - prev[1])
            curve += over * np.exp(-np.maximum(tt - gl * 0.7, 0) / 0.06) * (tt > gl * 0.5)
        else:
            curve -= 0.35 * np.exp(-np.maximum(tt, 0) / 0.05)   # entrada desde un poco abajo
        dur = (e_f - s_f) * FPS
        if dur > 0.45:
            depth = float(n.get("vib", 0.4)) * 0.7 * (1.0 - 0.7 * urban) * (1.0 - 0.6 * whisper)
            rate = 4.5 + float(n.get("vibRate", 0.5)) * 3.0
            ramp = np.clip((tt - 0.28) / 0.3, 0, 1)
            vib = depth * ramp * np.sin(2 * np.pi * rate * np.maximum(tt - 0.28, 0))
        else:
            vib = np.zeros(len(t_frames))
        mask = PITCH[t_frames] == midi
        CURVE[t_frames[mask]] = curve[mask]
        VIB[t_frames[mask]] = vib[mask]
        prev = (e_f, midi, SP[e_f - cd_len - 1].copy(), AP[e_f - cd_len - 1].copy())

    curve = CURVE
    # curvas dibujadas en Pillo Canta (32 valores por tiempo, -1..1)
    cv = req.get("curves") or {}
    res = float(cv.get("res", 32) or 32)
    frame_beat = (np.arange(total) * FPS) / spb

    def lane(name):
        arr = np.asarray(cv.get(name) or [], dtype=float)
        if arr.size == 0:
            return None
        xs = np.arange(arr.size) / res
        return np.interp(frame_beat, xs, arr, left=0.0, right=0.0)

    c_pitch, c_vol, c_breath, c_tens, c_form, c_fals = (lane(k) for k in ("pitch", "energy", "air", "tension", "formant", "falsetto"))
    c_vib = lane("vibrato")
    curve = curve + VIB * (np.maximum(0.0, 1.0 + c_vib) if c_vib is not None else 1.0)
    if c_pitch is not None:
        curve = curve + c_pitch * 2.0                      # +-2 semitonos
    # deriva lenta y natural (+-6 cents)
    drift = np.cumsum(rng.normal(0, 1, total))
    drift = np.convolve(drift - np.convolve(drift, np.ones(120) / 120, "same"), np.ones(30) / 30, "same")
    drift = drift / (np.max(np.abs(drift)) or 1) * 0.06
    f0 = np.where(F0 > 0, midi_hz(curve + drift + cents / 100.0), 0.0)

    # envolvente: suaviza entradas/salidas de cada frase
    g = np.convolve(G, np.ones(5) / 5, "same")
    level = 1.0 - 0.35 * soft + 0.25 * power - 0.3 * whisper
    if c_vol is not None:
        g = g * 10.0 ** (c_vol * 12.0 / 20.0)               # energia: +-12 dB
    if c_fals is not None:
        g = g * 10.0 ** (-np.maximum(c_fals, 0) * 3.0 / 20.0)   # el falsete suena algo mas flojo
    SP *= (np.maximum(g, 1e-3) * level)[:, None] ** 2

    # timbre: genero (formantes), brillo y aire
    freqs = np.linspace(0, FS / 2, SP.shape[1])
    base_exp = (gender - 0.5) * 0.5
    form = base_exp + (c_form * 0.3 if c_form is not None else 0.0)
    form = np.broadcast_to(np.asarray(form, dtype=float), (total,))
    if np.max(np.abs(form)) > 1e-3:
        bins_idx = np.arange(SP.shape[1])
        for t in range(total):
            a_t = 2.0 ** form[t]
            if abs(a_t - 1.0) < 1e-3:
                continue
            idx = np.clip(freqs / a_t, 0, FS / 2) / (FS / 2) * (SP.shape[1] - 1)
            SP[t] = np.interp(idx, bins_idx, SP[t])
    tilt_amt = bright * 0.5 + 0.35 * power - 0.35 * soft
    tilt_t = tilt_amt + (c_tens * 0.6 if c_tens is not None else np.zeros(total))
    if c_vol is not None:
        tilt_t = tilt_t + c_vol * 0.15                      # mas energia = algo mas brillante
    if c_fals is not None:
        tilt_t = tilt_t - c_fals * 0.45                     # falsete: menos armonicos altos
    if np.max(np.abs(tilt_t)) > 1e-3:
        logf = np.log(np.maximum(freqs, 200) / 1500.0)
        SP *= np.clip(np.exp(np.outer(tilt_t, logf)), 0.25, 4.0)
    air = np.clip(0.15 * soft + 0.75 * whisper + np.mean([n.get("breath", 0.2) for n in notes]) * 0.4, 0, 0.95)
    air_t = air + (c_breath * 0.5 if c_breath is not None else 0.0)
    if c_fals is not None:
        air_t = air_t + np.maximum(c_fals, 0) * 0.35        # falsete: mas aire
    air_t = np.clip(air_t, 0.0, 0.95)
    air_t = np.broadcast_to(np.asarray(air_t, dtype=float), (total,))
    AP = 1.0 - (1.0 - AP) * (1.0 - air_t[:, None])
    if whisper > 0.7:
        f0 = f0 * 0.0                               # susurro: sin tono

    y = pw.synthesize(np.ascontiguousarray(f0), np.ascontiguousarray(SP), np.ascontiguousarray(AP), FS, FP)
    # respiraciones colocadas a mano (ruido filtrado con forma de inspiracion)
    breaths = cv.get("breaths") or []
    if breaths:
        from scipy.signal import butter, sosfilt
        sos = butter(2, [700, 5500], btype="bandpass", fs=FS, output="sos")
        ref = float(np.sqrt(np.mean(y[np.abs(y) > 1e-4] ** 2))) if np.any(np.abs(y) > 1e-4) else 0.1
        rng_b = np.random.default_rng(11)
        for b in breaths:
            s0 = int(float(b.get("start", 0)) * spb * FS)
            ln = int(max(0.08, float(b.get("len", 0.5)) * spb) * FS)
            if s0 >= len(y) or ln <= 0:
                continue
            ln = min(ln, len(y) - s0)
            noise = sosfilt(sos, rng_b.normal(0, 1, ln))
            t = np.linspace(0, 1, ln)
            env = np.sin(np.pi * np.clip(t * 1.15, 0, 1)) ** 1.5 * (0.6 + 0.4 * t)
            noise = noise / (np.sqrt(np.mean(noise ** 2)) + 1e-9) * ref * 0.35 * float(b.get("level", 0.6))
            y[s0:s0 + ln] += noise * env
    peak = np.max(np.abs(y)) or 1.0
    return (y / peak * 0.85).astype(np.float32)


def main():
    with open(sys.argv[1], encoding="utf-8") as f:
        req = json.load(f)
    y = build(req)
    sf.write(req["out"], y, FS, subtype="PCM_16")
    print("OK", req["out"], round(len(y) / FS, 2), "s")


if __name__ == "__main__":
    main()
