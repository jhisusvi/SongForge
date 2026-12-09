"""Dictado para Jhivi: pasa voz a texto con Whisper (local, en tu GPU si hay).

Lo arranca server.py con el Python de ACE-Step (el que tiene torch) y se queda abierto:
lee una linea JSON por peticion en stdin ({"path": "...wav", "lang": "es"})
y responde una linea JSON en stdout ({"text": "..."} o {"error": "..."}).
Lo instala Instalar_Dictado.bat.
"""
import json
import sys
import wave

import numpy as np


def load_wav_16k(path):
    with wave.open(path, "rb") as w:
        sr, ch, sw, n = w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()
        raw = w.readframes(n)
    if sw == 2:
        x = np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0
    elif sw == 4:
        x = np.frombuffer(raw, dtype="<i4").astype(np.float32) / 2147483648.0
    else:
        x = (np.frombuffer(raw, dtype=np.uint8).astype(np.float32) - 128.0) / 128.0
    if ch > 1:
        x = x.reshape(-1, ch).mean(axis=1)
    if sr != 16000 and len(x) > 1:
        t_new = np.arange(0, len(x) * 16000 // sr) * (sr / 16000.0)
        x = np.interp(t_new, np.arange(len(x)), x).astype(np.float32)
    return x


def main():
    model_name = sys.argv[1] if len(sys.argv) > 1 else "small"
    import torch
    import whisper

    device = "cuda" if torch.cuda.is_available() else "cpu"
    model = whisper.load_model(model_name, device=device)
    print(json.dumps({"ready": True, "device": device, "model": model_name}), flush=True)

    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            req = json.loads(line)
            audio = load_wav_16k(req["path"])
            if len(audio) < 1600:
                print(json.dumps({"text": ""}), flush=True)
                continue
            words = bool(req.get("words"))
            res = model.transcribe(audio, language=req.get("lang", "es"), fp16=(device == "cuda"),
                                   task="transcribe", condition_on_previous_text=False,
                                   initial_prompt=req.get("prompt") or None, word_timestamps=words)
            out = {"text": res.get("text", "").strip()}
            if words:                     # palabras con su tiempo (para repartir la letra en las notas)
                out["words"] = [[w.get("word", "").strip(), float(w.get("start", 0)), float(w.get("end", 0))]
                                for seg in res.get("segments", []) for w in seg.get("words", [])]
            print(json.dumps(out, ensure_ascii=False), flush=True)
        except Exception as exc:  # el servidor le pasa el error a Pillo Studio
            print(json.dumps({"error": str(exc)}), flush=True)


if __name__ == "__main__":
    main()
