"""Voz cantada -> notas (para el piano roll de Pillo Canta).

Uso: python melody.py voz.wav salida.json bpm
Detecta el tono con pYIN, ignora el vibrato y los adornos muy cortos, y devuelve notas
en segundos y en tiempos. Ademas deja una copia 16 kHz mono (para sacar la letra con Whisper).
"""
import json
import sys

import numpy as np
import soundfile as sf


def main():
    import librosa
    src, out, bpm = sys.argv[1], sys.argv[2], float(sys.argv[3])
    x, sr = sf.read(src, dtype="float32", always_2d=True)
    y = librosa.resample(x.mean(axis=1), orig_sr=sr, target_sr=16000)
    wav16 = out[:-5] + "_16k.wav"
    sf.write(wav16, y, 16000, subtype="PCM_16")

    hop = 160                                   # 10 ms
    f0, voiced, prob = librosa.pyin(y, fmin=70, fmax=1000, sr=16000, frame_length=1024, hop_length=hop)
    rms = librosa.feature.rms(y=y, frame_length=1024, hop_length=hop)[0]
    n = min(len(f0), len(rms))
    f0, voiced, prob, rms = f0[:n], voiced[:n], prob[:n], rms[:n]
    loud = 20 * np.log10(rms + 1e-9) > (20 * np.log10(np.max(rms) + 1e-9) - 40)
    ok = voiced & loud
    midi = np.where(ok, librosa.hz_to_midi(np.where(ok, f0, 440.0)), np.nan)
    # suaviza (mediana de 5 frames) sin cruzar silencios
    sm = midi.copy()
    for i in range(n):
        if ok[i]:
            w = midi[max(0, i - 2): i + 3]
            w = w[~np.isnan(w)]
            sm[i] = np.median(w)

    notes = []
    i = 0
    dt = hop / 16000.0
    while i < n:
        if not ok[i]:
            i += 1
            continue
        start = i
        vals = [sm[i]]
        i += 1
        off = 0
        while i < n and ok[i]:
            ref = np.median(vals[-25:])
            if abs(sm[i] - ref) > 0.75:          # cambio de nota (el vibrato suele quedar por debajo)
                off += 1
                if off >= 4:
                    i -= off - 1
                    break
            else:
                off = 0
            vals.append(sm[i])
            i += 1
        end = i
        dur = (end - start) * dt
        if dur >= 0.07:
            core = np.array(vals[len(vals) // 5: max(len(vals) // 5 + 1, len(vals) * 4 // 5)])
            notes.append({"s": start * dt, "e": end * dt, "p": int(round(float(np.median(core))))})

    # une notas iguales casi pegadas
    merged = []
    for nt in notes:
        if merged and nt["p"] == merged[-1]["p"] and nt["s"] - merged[-1]["e"] < 0.06:
            merged[-1]["e"] = nt["e"]
        else:
            merged.append(nt)

    spb = 60.0 / max(30.0, bpm)
    q = 0.25                                     # rejilla de 1/16
    res = []
    for nt in merged:
        b0 = round(nt["s"] / spb / q) * q
        b1 = max(b0 + q, round(nt["e"] / spb / q) * q)
        if res and b0 < res[-1]["start"] + res[-1]["len"]:
            b0 = res[-1]["start"] + res[-1]["len"]
            if b1 <= b0:
                continue
        res.append({"start": b0, "len": b1 - b0, "pitch": nt["p"], "sec": nt["s"], "secEnd": nt["e"]})
    with open(out, "w", encoding="utf-8") as f:
        json.dump({"notes": res, "wav16": wav16, "seconds": n * dt}, f)
    print("OK", len(res), "notas", flush=True)


if __name__ == "__main__":
    main()
