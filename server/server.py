"""Servidor local de SongForge.

El plugin VST3 le envia estilo + letra + duracion y recibe la ruta de un WAV.
Por defecto pide la cancion a ACE-Step (API en http://127.0.0.1:8001).
Con la variable SONGFORGE_BACKEND=test genera un tono de prueba sin IA.
"""
import math
import os
import struct
import time
import wave
from pathlib import Path

import uvicorn
from fastapi import FastAPI, HTTPException
from pydantic import BaseModel

import acestep_client

HOST, PORT = "127.0.0.1", 8765  # solo accesible desde tu propio PC
BACKEND = os.environ.get("SONGFORGE_BACKEND", "acestep")  # "acestep" o "test"
OUT_DIR = Path.home() / "SongForge" / "output"
OUT_DIR.mkdir(parents=True, exist_ok=True)

app = FastAPI(title="SongForge local server")


class GenerateRequest(BaseModel):
    style: str = ""
    lyrics: str = ""
    duration: float = 30.0
    auto_duration: bool = False
    vocal_gender: str = "auto"  # auto | male | female
    exclude: str = ""
    other: str = ""
    max_mode: bool = False
    weirdness: float = 30.0  # 0-100
    style_influence: float = 50.0  # 0-100


def generate_test_tone(req: GenerateRequest, path: Path) -> None:
    """Seno de 440 Hz (max. 8 s), estereo, 48 kHz. Solo para probar el plugin."""
    sr = 48000
    seconds = min(max(req.duration, 1.0), 8.0)
    n = int(sr * seconds)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(sr)
        frames = bytearray()
        for i in range(n):
            s = int(0.25 * 32767 * math.sin(2 * math.pi * 440 * i / sr))
            frames += struct.pack("<hh", s, s)
        w.writeframes(bytes(frames))


def generate_audio(req: GenerateRequest, path: Path) -> None:
    if BACKEND == "test":
        generate_test_tone(req, path)
    else:
        acestep_client.generate(req, path)


@app.get("/health")
def health():
    return {"ok": True}


@app.post("/generate")
def generate(req: GenerateRequest):
    path = OUT_DIR / f"song_{int(time.time())}.wav"
    try:
        generate_audio(req, path)
    except Exception as exc:  # el plugin muestra este mensaje en su barra de estado
        raise HTTPException(status_code=500, detail=str(exc))
    return {"path": str(path)}


if __name__ == "__main__":
    uvicorn.run(app, host=HOST, port=PORT)
