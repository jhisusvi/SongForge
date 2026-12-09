"""Revisa los clips de una voz antes de entrenar y aparta los sucios.

Sucio = se cuela musica/bateria entre frases, hay poca voz cantada o el clip esta repetido.
Los apartados van a <dataset>/../descartados (no se borran). Siempre deja al menos ~90 s.
Uso: python clean_dataset.py carpeta_dataset
"""
import hashlib
import shutil
import sys
from pathlib import Path

import numpy as np
import soundfile as sf


def score(path):
    import librosa
    x, sr = sf.read(str(path), always_2d=True)
    y = librosa.resample(x.mean(axis=1), orig_sr=sr, target_sr=16000)
    dur = len(y) / 16000
    _, perc = librosa.effects.hpss(y)
    perc_share = float(np.sum(perc ** 2) / (np.sum(y ** 2) + 1e-12))
    f0, voiced, _ = librosa.pyin(y, fmin=90, fmax=900, sr=16000, frame_length=1024, hop_length=160)
    rms = librosa.feature.rms(y=y, frame_length=1024, hop_length=160)[0]
    n = min(len(rms), len(voiced))
    db = 20 * np.log10(rms[:n] + 1e-9)
    e = rms[:n] ** 2
    loud_unvoiced = (~voiced[:n]) & (db > db.max() - 30)
    bleed = float(e[loud_unvoiced].sum() / (e.sum() + 1e-12))
    vshare = float(np.mean(voiced))
    bad = bleed > 0.15 or vshare < 0.60 or perc_share > 0.32
    # cuanto mas bajo, mejor
    s = bleed * 2.0 + perc_share + (1.0 - vshare)
    digest = hashlib.md5(np.round(y[: 16000 * 3] * 2000).astype(np.int16).tobytes()).hexdigest()
    return dur, bad, s, digest, bleed, perc_share, vshare


def main():
    ds = Path(sys.argv[1])
    clips = sorted(ds.glob("*.wav"))
    if not clips:
        print("Limpieza: no hay clips")
        return
    info, seen = [], set()
    for c in clips:
        try:
            dur, bad, s, dig, bleed, perc, vs = score(c)
        except Exception as exc:  # noqa: BLE001
            print("Limpieza: no pude analizar", c.name, exc)
            continue
        dup = dig in seen
        seen.add(dig)
        info.append((c, dur, bad or dup, s, dup, bleed, perc, vs))
    total = sum(i[1] for i in info)
    keep = [i for i in info if not i[2]]
    kept_s = sum(i[1] for i in keep)
    if kept_s < 90.0:                       # muy poco limpio: rescata los menos malos
        rest = sorted([i for i in info if i[2] and not i[4]], key=lambda i: i[3])
        for i in rest:
            if kept_s >= 90.0:
                break
            keep.append(i)
            kept_s += i[1]
    keep_set = {i[0] for i in keep}
    out = ds.parent / "descartados"
    moved = 0
    for i in info:
        if i[0] not in keep_set:
            out.mkdir(exist_ok=True)
            shutil.move(str(i[0]), str(out / i[0].name))
            moved += 1
            why = "repetido" if i[4] else f"musica {i[5]*100:.0f}% / golpes {i[6]*100:.0f}% / voz {i[7]*100:.0f}%"
            print(f"Limpieza: aparto {i[0].name} ({why})")
    # muestra de referencia: el clip limpio mas largo
    sample = ds.parent / "sample.wav"
    good = sorted([i for i in keep if not i[2]] or keep, key=lambda i: (-i[1], i[3]))
    if good and sample.exists():
        shutil.copy2(str(good[0][0]), str(sample))
    print(f"Limpieza: me quedo con {len(keep_set)} de {len(info)} clips "
          f"({kept_s/60:.1f} de {total/60:.1f} min de voz). Apartados: {moved}", flush=True)


if __name__ == "__main__":
    main()
