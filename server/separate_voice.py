"""Voz limpia para entrenar: 3 pasadas con modelos Roformer (audio-separator).

1) Voz / instrumental        (MelBand Roformer, Kimberley Jensen)
2) Voz principal / coros     (MelBand Roformer Karaoke, aufr33 + viperx)
3) Voz seca / reverb y eco   (MelBand Roformer De-Reverb, anvuew)
Uso: python separate_voice.py entrada.wav carpeta_salida
Escribe vocals.wav (voz limpia), backing.wav (coros), reverb.wav y other.wav (instrumental).
"""
import shutil
import sys
from pathlib import Path

MODELS = [
    ("vocals_mel_band_roformer.ckpt", {"Vocals": "p1_vocals", "Other": "other"}, "p1_vocals"),
    ("mel_band_roformer_karaoke_aufr33_viperx_sdr_10.1956.ckpt", {"Vocals": "p2_lead", "Instrumental": "backing"}, "p2_lead"),
    ("dereverb_mel_band_roformer_anvuew_sdr_19.1729.ckpt", {"noreverb": "vocals", "reverb": "reverb"}, "vocals"),
]


def main() -> int:
    src = Path(sys.argv[1])
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    models = Path.home() / "SongForge" / "modelos_separador"
    models.mkdir(parents=True, exist_ok=True)

    import torch
    print("GPU:", torch.cuda.is_available(), flush=True)
    from audio_separator.separator import Separator
    sep = Separator(output_dir=str(out), model_file_dir=str(models), output_format="WAV", log_level=30)
    cur = src
    for k, (model, names, nxt) in enumerate(MODELS, 1):
        print(f"PASO {k}/3: {model}", flush=True)
        sep.load_model(model)
        files = sep.separate(str(cur), custom_output_names=names)
        produced = {Path(f).stem: out / Path(f).name for f in files}
        if nxt not in produced:
            raise RuntimeError(f"El paso {k} no devolvio '{nxt}': {list(produced)}")
        cur = produced[nxt]
    for tmp in ("p1_vocals", "p2_lead"):
        p = out / f"{tmp}.wav"
        if p.exists():
            p.unlink()
    print("OK", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
