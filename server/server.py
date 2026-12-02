"""Servidor local de SongForge.

El plugin VST3 le envia estilo + letra + duracion y recibe la ruta de un WAV.
Por defecto pide la cancion a ACE-Step (API en http://127.0.0.1:8001).
Con la variable SONGFORGE_BACKEND=test genera un tono de prueba sin IA.
"""
import math
import os
import struct
import subprocess
import threading
import time
import urllib.request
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

CONFIG_FILE = Path.home() / "SongForge" / "config.ini"
LOG_FILE = Path.home() / "SongForge" / "acestep.log"
ACESTEP_URL = os.environ.get("ACESTEP_URL", "http://127.0.0.1:8001")
_acestep_proc = None  # solo si lo arrancamos nosotros
_clients = 0  # plugins que han avisado con /hello
_lock = threading.Lock()


def read_config() -> dict:
    """config.ini: lineas clave=valor (lo crea Instalar_Autoarranque.bat)."""
    cfg = {}
    try:
        for line in CONFIG_FILE.read_text(encoding="utf-8").splitlines():
            if "=" in line and not line.strip().startswith("#"):
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    except OSError:
        pass
    return cfg


def acestep_alive() -> bool:
    try:
        with urllib.request.urlopen(ACESTEP_URL + "/health", timeout=2):
            return True
    except Exception:
        return False


def start_acestep() -> None:
    """Enciende ACE-Step (sin ventana) si no esta ya en marcha."""
    global _acestep_proc
    if BACKEND == "test" or acestep_alive():
        return
    folder = read_config().get("acestep_dir", "")
    bat = Path(folder) / "start_api_server.bat"
    if not bat.is_file():
        print(f"[SongForge] No encuentro {bat}. Ejecuta Instalar_Autoarranque.bat.")
        return
    log = open(LOG_FILE, "ab")
    _acestep_proc = subprocess.Popen(
        ["cmd.exe", "/c", str(bat)],
        cwd=folder,
        stdin=subprocess.DEVNULL,
        stdout=log,
        stderr=log,
        creationflags=0x08000000,  # CREATE_NO_WINDOW
    )
    print("[SongForge] Arrancando ACE-Step...")


def wait_for_acestep(seconds: int = 240) -> None:
    end = time.time() + seconds
    while time.time() < end:
        if acestep_alive():
            return
        time.sleep(2)
    raise RuntimeError("ACE-Step no responde. Revisa ~/SongForge/acestep.log")


def stop_everything() -> None:
    """Cierra ACE-Step (y sus procesos hijos) y despues este servidor."""
    if _acestep_proc is not None:
        subprocess.run(
            ["taskkill", "/F", "/T", "/PID", str(_acestep_proc.pid)],
            capture_output=True,
            creationflags=0x08000000,
        )
    os._exit(0)


def _delayed_stop_if_idle() -> None:
    time.sleep(10)  # margen por si otro plugin se abre justo ahora
    with _lock:
        if _clients <= 0:
            stop_everything()


@app.on_event("startup")
def _startup() -> None:
    threading.Thread(target=start_acestep, daemon=True).start()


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
        wait_for_acestep()
        acestep_client.generate(req, path)


class SeparateRequest(BaseModel):
    path: str
    model: str = "htdemucs"


@app.post("/separate")
def separate(req: SeparateRequest):
    """Separa una cancion en voz/bateria/bajo/otros (Demucs). Lo instala Instalar_Separador.bat."""
    py = read_config().get("demucs_python", "")
    if not py or not Path(py).exists():
        raise HTTPException(status_code=500, detail="El separador no esta instalado: ejecuta Instalar_Separador.bat")
    src = Path(req.path)
    if not src.exists():
        raise HTTPException(status_code=400, detail="No encuentro el audio a separar")
    out = OUT_DIR / f"stems_{int(time.time())}"
    out.mkdir(parents=True, exist_ok=True)
    script = Path(__file__).with_name("separate.py")
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    proc = subprocess.run([py, str(script), str(src), str(out), req.model],
                          capture_output=True, text=True, creationflags=flags)
    try:
        with open(Path.home() / "SongForge" / "separate.log", "a", encoding="utf-8") as log:
            log.write(proc.stdout + "\n" + proc.stderr + "\n")
    except OSError:
        pass
    if proc.returncode != 0:
        tail = (proc.stderr.strip().splitlines() or ["error desconocido"])[-1]
        raise HTTPException(status_code=500, detail="Fallo el separador: " + tail)
    stems = {n: str(out / f"{n}.wav") for n in ("vocals", "drums", "bass", "other") if (out / f"{n}.wav").exists()}
    return {"stems": stems}


class ConvertRequest(BaseModel):
    source: str          # audio con la voz a cambiar (mejor una voz aislada)
    target: str          # muestra limpia de la voz nueva (10-30 s)
    steps: int = 30
    f0: bool = True      # True para canto


@app.post("/convert")
def convert(req: ConvertRequest):
    """Cambia la voz de un audio por otra (Seed-VC). Lo instala Instalar_Voz.bat."""
    cfg = read_config()
    py, folder = cfg.get("seedvc_python", ""), cfg.get("seedvc_dir", "")
    if not py or not Path(py).exists() or not folder or not (Path(folder) / "inference.py").exists():
        raise HTTPException(status_code=500, detail="El cambio de voz no esta instalado: ejecuta Instalar_Voz.bat")
    for p in (req.source, req.target):
        if not Path(p).exists():
            raise HTTPException(status_code=400, detail="No encuentro el audio: " + p)
    out = OUT_DIR / f"vc_{int(time.time())}"
    out.mkdir(parents=True, exist_ok=True)
    cmd = [py, "inference.py", "--source", req.source, "--target", req.target, "--output", str(out),
           "--diffusion-steps", str(max(4, min(100, req.steps))), "--fp16", "True",
           "--f0-condition", "True" if req.f0 else "False"]
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    proc = subprocess.run(cmd, cwd=folder, capture_output=True, text=True, creationflags=flags)
    try:
        with open(Path.home() / "SongForge" / "convert.log", "a", encoding="utf-8") as log:
            log.write(" ".join(cmd) + "\n" + proc.stdout + "\n" + proc.stderr + "\n")
    except OSError:
        pass
    wavs = sorted(out.glob("*.wav"), key=lambda p: p.stat().st_mtime, reverse=True)
    if proc.returncode != 0 or not wavs:
        tail = (proc.stderr.strip().splitlines() or ["error desconocido"])[-1]
        raise HTTPException(status_code=500, detail="Fallo el cambio de voz: " + tail)
    return {"path": str(wavs[0])}


@app.get("/health")
def health():
    return {"ok": True}


@app.post("/hello")
def hello():
    global _clients
    with _lock:
        _clients += 1
    return {"clients": _clients}


@app.post("/bye")
def bye():
    global _clients
    with _lock:
        _clients = max(0, _clients - 1)
        idle = _clients == 0
    if idle:
        threading.Thread(target=_delayed_stop_if_idle, daemon=True).start()
    return {"clients": _clients}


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
