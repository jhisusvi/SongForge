"""Separa una cancion en voz / bateria / bajo / otros con Demucs (htdemucs).

Uso: python separate.py entrada.wav carpeta_salida [modelo]
No usa torchaudio para leer/escribir (solo soundfile), asi funciona con cualquier version de torch.
Usa la GPU si hay; si se queda sin memoria (ACE-Step tambien usa la GPU), repite en CPU.
"""
import sys
from pathlib import Path

import numpy as np
import soundfile as sf
import torch


def main() -> int:
    src = sys.argv[1]
    out = Path(sys.argv[2])
    model_name = sys.argv[3] if len(sys.argv) > 3 else "htdemucs"
    out.mkdir(parents=True, exist_ok=True)

    from demucs.apply import apply_model
    from demucs.pretrained import get_model
    import torchaudio.functional as AF

    data, sr = sf.read(src, dtype="float32", always_2d=True)  # (muestras, canales)
    wav = torch.from_numpy(np.ascontiguousarray(data.T))
    if wav.shape[0] == 1:
        wav = wav.repeat(2, 1)
    elif wav.shape[0] > 2:
        wav = wav[:2]

    model = get_model(model_name)
    model.eval()
    target_sr = int(model.samplerate)
    if sr != target_sr:
        wav = AF.resample(wav, sr, target_sr)

    ref = wav.mean(0)
    mean, std = ref.mean(), ref.std() + 1e-8
    norm = (wav - mean) / std

    def run(device: str):
        m = model.to(device)
        with torch.no_grad():
            return apply_model(m, norm[None].to(device), device=device, split=True,
                               overlap=0.25, shifts=1, progress=False)[0]

    device = "cuda" if torch.cuda.is_available() else "cpu"
    try:
        sources = run(device)
    except RuntimeError as exc:
        if device == "cuda" and "out of memory" in str(exc).lower():
            print("Sin memoria en la GPU, repito en CPU...", flush=True)
            torch.cuda.empty_cache()
            sources = run("cpu")
        else:
            raise

    sources = sources.cpu() * std + mean
    for name, s in zip(model.sources, sources):
        sf.write(str(out / f"{name}.wav"), s.numpy().T, target_sr, subtype="PCM_24")
    print("OK", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
