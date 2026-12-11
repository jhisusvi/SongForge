"""Servidor local de SongForge.

El plugin VST3 le envia estilo + letra + duracion y recibe la ruta de un WAV.
Por defecto pide la cancion a ACE-Step (API en http://127.0.0.1:8001).
Con la variable SONGFORGE_BACKEND=test genera un tono de prueba sin IA.
"""
import math
import os
import re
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
    cloud: bool = False  # True = generar en la nube (Modal) con cloud_song.py
    versions: int = 1    # 1 o 2 versiones de la misma cancion (como Suno)
    instrumental: bool = False
    variety: float = 50.0        # 0-100: cuanto se parecen las versiones entre si
    sample_query: str = ""       # modo Sencillo: descripcion; el modelo de lenguaje de ACE-Step escribe estilo y letra
    reference_audio: str = ""    # audio de referencia (estilo y sonido)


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


def generate_audio(req: GenerateRequest, path: Path) -> list:
    if BACKEND == "test":
        generate_test_tone(req, path)
    else:
        wait_for_acestep()
        return acestep_client.generate(req, path)
    return [path]


class SeparateRequest(BaseModel):
    path: str
    model: str = "htdemucs"


@app.post("/separate")
def separate(req: SeparateRequest):
    """Separa una cancion en voz/bateria/bajo/otros (Demucs). Lo instala Instalar_Separador.bat."""
    clean = req.model == "voz_limpia"
    cfg = read_config()
    py = cfg.get("voxsep_python" if clean else "demucs_python", "")
    if not py or not Path(py).exists():
        raise HTTPException(status_code=500, detail=("La separacion de voz limpia no esta instalada: ejecuta Instalar_Voz_Limpia.bat"
                                                     if clean else "El separador no esta instalado: ejecuta Instalar_Separador.bat"))
    src = Path(req.path)
    if not src.exists():
        raise HTTPException(status_code=400, detail="No encuentro el audio a separar")
    out = OUT_DIR / (f"voz_limpia_{int(time.time())}" if clean else f"stems_{int(time.time())}")
    out.mkdir(parents=True, exist_ok=True)
    script = Path(__file__).with_name("separate_voice.py" if clean else "separate.py")
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    args = [py, str(script), str(src), str(out)] + ([] if clean else [req.model])
    proc = subprocess.run(args, capture_output=True, text=True, encoding="utf-8", errors="replace",
                          creationflags=flags, env=_hf_env() if clean else None)
    try:
        with open(Path.home() / "SongForge" / "separate.log", "a", encoding="utf-8") as log:
            log.write(proc.stdout + "\n" + proc.stderr + "\n")
    except OSError:
        pass
    if proc.returncode != 0:
        tail = (proc.stderr.strip().splitlines() or ["error desconocido"])[-1]
        raise HTTPException(status_code=500, detail="Fallo el separador: " + tail)
    stems = {n: str(out / f"{n}.wav") for n in ("vocals", "backing", "drums", "bass", "other") if (out / f"{n}.wav").exists()}
    return {"stems": stems}


def _hf_env() -> dict:
    """Entorno para Seed-VC: sin el descargador 'xet' de Hugging Face (en Windows falla con 'entity not found')."""
    env = dict(os.environ)
    # el servidor corre dentro de otro entorno de Python (ACE-Step): no se lo pasamos al entorno de voz
    for k in list(env):
        if k in ("PYTHONHOME", "PYTHONPATH", "VIRTUAL_ENV", "PYTHONEXECUTABLE", "__PYVENV_LAUNCHER__") or k.startswith("UV_INTERNAL"):
            env.pop(k, None)
    env["HF_HUB_DISABLE_XET"] = "1"
    env["HF_HUB_ENABLE_HF_TRANSFER"] = "0"
    env["PYTHONIOENCODING"] = "utf-8"
    return env


class ConvertRequest(BaseModel):
    source: str          # audio con la voz a cambiar (mejor una voz aislada)
    target: str          # muestra limpia de la voz nueva (10-30 s)
    steps: int = 30
    f0: bool = True      # True para canto
    semitones: int = 0   # transposicion
    formant: float = 0.0 # -50..50: voz mas madura (-) o mas juvenil (+)
    checkpoint: str = "" # modelo entrenado (vacio = modelo base)
    config: str = ""


@app.post("/convert")
def convert(req: ConvertRequest):
    """Cambia la voz de un audio por otra (Seed-VC). Lo instala Instalar_Voz.bat."""
    try:
        return _convert_impl(req)
    except HTTPException:
        raise
    except Exception as exc:  # noqa: BLE001
        import traceback
        try:
            with open(Path.home() / "SongForge" / "convert.log", "a", encoding="utf-8") as log:
                log.write("ERROR INTERNO\n" + traceback.format_exc() + "\n")
        except OSError:
            pass
        raise HTTPException(status_code=500, detail="Fallo interno del servidor: " + type(exc).__name__ + ": " + str(exc))


def _convert_impl(req: ConvertRequest):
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
    if req.semitones:
        cmd += ["--semi-tone-shift", str(max(-24, min(24, req.semitones)))]
    if req.checkpoint and req.config:
        cmd += ["--checkpoint", req.checkpoint, "--config", req.config]
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    def _run():
        pr = subprocess.run(cmd, cwd=folder, capture_output=True, text=True, encoding="utf-8", errors="replace",
                            creationflags=flags, env=_hf_env())
        pr.stdout, pr.stderr = pr.stdout or "", pr.stderr or ""
        try:
            with open(Path.home() / "SongForge" / "convert.log", "a", encoding="utf-8") as log:
                log.write(" ".join(cmd) + "\n" + pr.stdout + "\n" + pr.stderr + "\n")
        except OSError:
            pass
        return pr

    proc = _run()
    if proc.returncode != 0 and ("entity not found" in proc.stderr or "xet" in proc.stderr.lower()):
        # el descargador 'hf_xet' falla en Windows: lo quitamos del entorno de voz y reintentamos una vez
        try:
            subprocess.run([py, "-m", "pip", "uninstall", "-y", "hf_xet"], capture_output=True, text=True,
                           creationflags=flags, timeout=180)
        except Exception:  # noqa: BLE001
            pass
        proc = _run()
    wavs = sorted(out.glob("*.wav"), key=lambda p: p.stat().st_mtime, reverse=True)
    if proc.returncode != 0 or not wavs:
        lines = [l.strip() for l in proc.stderr.strip().splitlines() if l.strip()] or ["error desconocido"]
        tail = " | ".join(lines[-6:])
        raise HTTPException(status_code=500, detail="Fallo el cambio de voz: " + tail)
    # repaso: misma duracion y volumen que la original, sin colas inventadas, sin graves de mas y sin saturar
    try:
        post = subprocess.run([py, str(Path(__file__).with_name("vc_post.py")), str(wavs[0]), req.source, str(req.formant)],
                              capture_output=True, text=True, encoding="utf-8", errors="replace",
                              creationflags=flags, env=_hf_env(), timeout=900)
        with open(Path.home() / "SongForge" / "convert.log", "a", encoding="utf-8") as log:
            log.write("repaso: " + (post.stdout or "") + (post.stderr or "")[-800:] + "\n")
    except Exception:  # noqa: BLE001
        pass
    return {"path": str(wavs[0])}



# ---------------- texto a voz (voces de Windows; despues se puede pasar por Seed-VC) ----------------
class TtsRequest(BaseModel):
    text: str
    voice: str = ""      # nombre de la voz de Windows (vacio = la predeterminada)
    rate: int = 0        # -10 .. 10


def _powershell(script: str, timeout: int = 120):
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    return subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", script],
                          capture_output=True, text=True, creationflags=flags, timeout=timeout, encoding="utf-8", errors="replace")


@app.post("/tts_voices")
def tts_voices():
    script = ("Add-Type -AssemblyName System.Speech; $s = New-Object System.Speech.Synthesis.SpeechSynthesizer; "
              "$s.GetInstalledVoices() | Where-Object { $_.Enabled } | ForEach-Object { $_.VoiceInfo.Name + '|' + $_.VoiceInfo.Culture.Name }")
    try:
        proc = _powershell(script, 30)
    except Exception as exc:  # noqa: BLE001
        raise HTTPException(status_code=500, detail="No pude listar las voces: " + str(exc))
    voices = [l.strip() for l in proc.stdout.splitlines() if "|" in l]
    return {"voices": voices}


@app.post("/tts")
def tts(req: TtsRequest):
    text = req.text.strip()
    if not text:
        raise HTTPException(status_code=400, detail="No hay texto")
    out = OUT_DIR / f"tts_{int(time.time() * 1000)}.wav"
    txt = OUT_DIR / f"tts_{int(time.time() * 1000)}.txt"
    txt.write_text(text, encoding="utf-8")
    rate = max(-10, min(10, req.rate))
    voice = req.voice.replace("'", "")
    script = ("Add-Type -AssemblyName System.Speech; $s = New-Object System.Speech.Synthesis.SpeechSynthesizer; "
              + ("$s.SelectVoice('" + voice + "'); " if voice else "")
              + f"$s.Rate = {rate}; $s.SetOutputToWaveFile('{out}'); "
              + f"$s.Speak([System.IO.File]::ReadAllText('{txt}', [System.Text.Encoding]::UTF8)); $s.Dispose()")
    try:
        proc = _powershell(script, 300)
    except Exception as exc:  # noqa: BLE001
        raise HTTPException(status_code=500, detail="Fallo el texto a voz: " + str(exc))
    finally:
        try:
            txt.unlink()
        except OSError:
            pass
    if proc.returncode != 0 or not out.exists():
        tail = (proc.stderr.strip().splitlines() or ["error desconocido"])[-1]
        raise HTTPException(status_code=500, detail="Fallo el texto a voz: " + tail)
    return {"path": str(out)}


# ---------------- entrenamiento de voces (Seed-VC fine-tuning) ----------------
TRAIN = {"running": False, "name": "", "proc": None, "returncode": None, "log": None, "started": 0.0, "steps": 0}
TRAIN_LOCK = threading.Lock()


class TrainRequest(BaseModel):
    name: str
    dataset: str         # carpeta con clips de audio (1-30 s) de la voz
    steps: int = 1000
    singing: bool = True
    cloud: bool = False  # True = entrenar en la nube (Modal) con cloud_train.py
    clean: bool = True   # aparta antes los clips con musica o repetidos (clean_dataset.py)


def _train_config(folder: Path, singing: bool):
    presets = folder / "configs" / "presets"
    pattern = "*whisper_base_f0_44k*.yml" if singing else "*xlsr_tiny*.yml"
    found = sorted(presets.glob(pattern))
    return found[0] if found else None


def _train_worker(cmd, folder, log_path, clean_cmd=None):
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    with open(log_path, "w", encoding="utf-8", errors="replace") as log:
        if clean_cmd:
            log.write("Revisando los clips (aparto los que tienen musica o estan repetidos)...\n")
            log.flush()
            try:
                subprocess.run(clean_cmd, stdout=log, stderr=subprocess.STDOUT, creationflags=flags, env=_hf_env(), timeout=3600)
            except Exception as exc:  # noqa: BLE001
                log.write(f"Limpieza saltada: {exc}\n")
            log.flush()
        proc = subprocess.Popen(cmd, cwd=folder, stdout=log, stderr=subprocess.STDOUT, creationflags=flags, env=_hf_env())
        TRAIN["proc"] = proc
        code = proc.wait()
    TRAIN["returncode"] = code
    TRAIN["running"] = False


@app.post("/train")
def train(req: TrainRequest):
    cfg = read_config()
    py, folder = cfg.get("seedvc_python", ""), cfg.get("seedvc_dir", "")
    if not py or not Path(py).exists() or not (Path(folder) / "train.py").exists():
        raise HTTPException(status_code=500, detail="El cambio de voz no esta instalado: ejecuta Instalar_Voz.bat")
    if not Path(req.dataset).is_dir():
        raise HTTPException(status_code=400, detail="No encuentro la carpeta de audios de la voz")
    config = _train_config(Path(folder), req.singing)
    if config is None:
        raise HTTPException(status_code=500, detail="No encuentro la configuracion de entrenamiento de Seed-VC")
    name = "".join(c for c in req.name if c.isalnum() or c in "-_") or "voz"
    with TRAIN_LOCK:
        if TRAIN["running"]:
            raise HTTPException(status_code=409, detail="Ya hay un entrenamiento en marcha")
        steps = max(100, min(20000, req.steps))
        if req.cloud:
            if cfg.get("cloud_ready", "") != "1":
                raise HTTPException(status_code=500, detail="La nube no esta configurada: ejecuta Instalar_Nube.bat")
            out_dir = Path(folder) / "runs" / name
            cmd = [py, "-m", "modal", "run", "--detach", str(Path(__file__).with_name("cloud_train.py")),
                   "--name", name, "--dataset", req.dataset, "--steps", str(steps),
                   "--singing" if req.singing else "--no-singing", "--out", str(out_dir)]
        else:
            cmd = [py, "train.py", "--config", str(config), "--dataset-dir", req.dataset, "--run-name", name,
                   "--batch-size", "2", "--max-steps", str(steps), "--max-epochs", "1000",
                   "--save-every", str(max(100, min(500, steps // 2))), "--num-workers", "0"]
        log_path = Path.home() / "SongForge" / f"train_{name}.log"
        TRAIN.update(running=True, name=name, returncode=None, log=str(log_path), started=time.time(), steps=steps)
        clean_cmd = [py, str(Path(__file__).with_name("clean_dataset.py")), req.dataset] if req.clean else None
        threading.Thread(target=_train_worker, args=(cmd, folder, log_path, clean_cmd), daemon=True).start()
    return {"started": True, "name": name}


@app.get("/train_status")
def train_status():
    cfg = read_config()
    folder = cfg.get("seedvc_dir", "")
    out = {"running": TRAIN["running"], "name": TRAIN["name"], "returncode": TRAIN["returncode"], "log": "",
           "checkpoint": "", "config": "", "seconds": int(time.time() - TRAIN["started"]) if TRAIN["started"] else 0}
    step = 0
    if TRAIN["log"]:
        try:
            text = Path(TRAIN["log"]).read_text(encoding="utf-8", errors="replace").replace("\r", "\n")
            out["log"] = "\n".join([ln for ln in text.splitlines() if ln.strip()][-6:])
            for m in re.finditer(r"(?i)(?:global[_ ]?step|steps?|iter(?:ation)?s?)\D{0,6}(\d+)", text[-20000:]):
                step = max(step, int(m.group(1)))
        except OSError:
            pass
    if TRAIN["name"] and folder:
        run = Path(folder) / "runs" / TRAIN["name"]
        pths = sorted(run.glob("*.pth"), key=lambda p: p.stat().st_mtime, reverse=True) if run.exists() else []
        ymls = sorted(run.glob("*.yml")) if run.exists() else []
        if pths and ymls:
            out["checkpoint"], out["config"] = str(pths[0]), str(ymls[0])
        for p in pths:
            m = re.search(r"(\d{3,})", p.stem)
            if m:
                step = max(step, int(m.group(1)))
    total = int(TRAIN.get("steps") or 0)
    out["step"], out["steps"] = step, total
    out["progress"] = min(0.99, step / total) if (total > 0 and step > 0) else -1.0
    return out


@app.post("/train_stop")
def train_stop():
    proc = TRAIN.get("proc")
    if TRAIN["running"] and proc is not None:
        try:
            proc.terminate()
        except OSError:
            pass
    return {"ok": True}


# ---------------------------------------------------------------------------
# Dictado (voz a texto) para el chat de Jhivi. Lo instala Instalar_Dictado.bat.
_stt_proc = None
_stt_lock = threading.Lock()
_stt_last = 0.0
STT_IDLE_SECONDS = 600  # si no se usa en 10 min se cierra y libera la GPU


def _stt_start():
    global _stt_proc
    cfg = read_config()
    py = cfg.get("stt_python", "")
    if not py or not Path(py).exists():
        raise HTTPException(status_code=500, detail="El dictado no esta instalado: ejecuta Instalar_Dictado.bat")
    script = Path(__file__).with_name("stt_worker.py")
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    env = _hf_env()
    log = open(Path.home() / "SongForge" / "stt.log", "a", encoding="utf-8")
    _stt_proc = subprocess.Popen([py, str(script), cfg.get("stt_model", "small")],
                                 stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log,
                                 text=True, encoding="utf-8", creationflags=flags, env=env, bufsize=1)
    first = _stt_proc.stdout.readline()
    if not first:
        _stt_proc = None
        raise HTTPException(status_code=500, detail="El dictado no arranco. Revisa ~/SongForge/stt.log")
    threading.Thread(target=_stt_idle_watch, daemon=True).start()


def _stt_idle_watch():
    global _stt_proc
    while True:
        time.sleep(30)
        with _stt_lock:
            if _stt_proc is None:
                return
            if time.time() - _stt_last > STT_IDLE_SECONDS:
                try:
                    _stt_proc.kill()
                except OSError:
                    pass
                _stt_proc = None
                return


# ---------------- Pillo Canta: voz guia cantada a partir de notas + silabas ----------------
class SingRequest(BaseModel):
    notes: list            # [{start, len, pitch, lyric, vib, vibRate, breath, tension, glide}] (start/len en tiempos)
    bpm: float = 95.0
    style: dict = {}
    language: str = "es"


_VOWELS = set("aeiouáéíóúüAEIOUÁÉÍÓÚÜ")


def _speakable(syl: str) -> str:
    """Texto que la voz de Windows pronuncia bien suelto (sin deletrear)."""
    t = re.sub(r"[^\wáéíóúüñÁÉÍÓÚÜÑ']", "", syl).lower()
    if t == "y":
        return "i"
    return t


def _phon_text(phon: str) -> str:
    """Fonemas de Pillo Canta (k e, ch i, x o...) -> texto que la voz de Windows lee igual."""
    ps = [p for p in re.split(r"[\s\[\],]+", str(phon).lower()) if p]
    out = ""
    for i, p in enumerate(ps):
        nxt = ps[i + 1] if i + 1 < len(ps) else ""
        if p == "k":
            out += "qu" if nxt in ("e", "i") else "c"
        elif p == "x":
            out += "j"
        elif p == "g":
            out += "gu" if nxt in ("e", "i") else "g"
        elif p == "s":
            out += "s"
        elif p == "rr":
            out += "rr" if out else "r"
        elif p == "y":
            out += "y"
        else:
            out += p
    return out or "la"


def _ensure_pyworld(py: str):
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    chk = subprocess.run([py, "-c", "import pyworld, soundfile, librosa"], capture_output=True, text=True,
                         creationflags=flags, env=_hf_env())
    if chk.returncode == 0:
        return
    errors = []
    for cmd in ([py, "-m", "pip", "install", "pyworld", "soundfile", "librosa"],
                ["uv", "pip", "install", "--python", py, "pyworld", "soundfile", "librosa"]):
        try:
            r = subprocess.run(cmd, capture_output=True, text=True, creationflags=flags, timeout=900, env=_hf_env())
            if r.returncode == 0:
                return
            errors.append(" ".join(cmd[:4]) + ": " + ((r.stderr or r.stdout or "").strip().splitlines() or ["?"])[-1])
        except Exception as exc:  # noqa: BLE001
            errors.append(" ".join(cmd[:4]) + ": " + str(exc))
    try:
        with open(Path.home() / "SongForge" / "canta.log", "a", encoding="utf-8") as log:
            log.write("pyworld no se pudo instalar en " + py + "\n" + "\n".join(errors) + "\n")
    except OSError:
        pass
    raise HTTPException(status_code=500, detail="No pude instalar pyworld en el entorno de voz (Instalar_Voz.bat)")


@app.post("/sing")
def sing(req: SingRequest):
    cfg = read_config()
    # la voz guia necesita pyworld: mejor el entorno de voz limpia (tiene pip); si no, el de Seed-VC
    py = ""
    for key in ("voxsep_python", "seedvc_python"):
        cand = cfg.get(key, "")
        if cand and Path(cand).exists():
            py = cand
            break
    if not py:
        raise HTTPException(status_code=500, detail="Pillo Canta usa el entorno de voz: ejecuta antes Instalar_Voz_Limpia.bat o Instalar_Voz.bat")
    notes = sorted([dict(n) for n in req.notes], key=lambda n: float(n.get("start", 0)))
    if not notes:
        raise HTTPException(status_code=400, detail="No hay notas")
    # silabas sin vocal (p. ej. "s") se pegan a la anterior; "+"/"-" alargan la vocal anterior
    texts = []
    for n in notes:
        lyr = str(n.get("lyric", "")).strip()
        if lyr in ("", "+", "-"):
            n["lyric"] = "+"
            texts.append(None)
            continue
        sp = _phon_text(n["phon"]) if n.get("phon") else _speakable(lyr)
        if not any(c in _VOWELS for c in sp) and texts and texts[-1]:
            texts[-1] = texts[-1] + sp
            n["lyric"] = "+"
            texts.append(None)
            continue
        texts.append(sp or "la")

    work = OUT_DIR / f"canta_{int(time.time() * 1000)}"
    work.mkdir(parents=True, exist_ok=True)
    uniq = {}
    for t in texts:
        if t and t not in uniq:
            uniq[t] = str(work / f"s{len(uniq)}.wav")
    lst = work / "silabas.txt"
    lst.write_text("\n".join(f"{path}|{t}" for t, path in uniq.items()), encoding="utf-8")
    culture = "en" if req.language == "en" else "es"
    script = ("Add-Type -AssemblyName System.Speech; $s = New-Object System.Speech.Synthesis.SpeechSynthesizer; "
              f"$v = $s.GetInstalledVoices() | Where-Object {{ $_.Enabled -and $_.VoiceInfo.Culture.Name -like '{culture}*' }} | Select-Object -First 1; "
              "if ($v) { $s.SelectVoice($v.VoiceInfo.Name) }; $s.Rate = -3; "
              f"foreach ($l in [System.IO.File]::ReadAllLines('{lst}', [System.Text.Encoding]::UTF8)) {{ "
              "$p = $l.Split('|'); $s.SetOutputToWaveFile($p[0]); $s.Speak($p[1]); $s.SetOutputToNull() }; $s.Dispose(); "
              "if ($v) { 'VOZ ' + $v.VoiceInfo.Name } else { 'SIN_VOZ_IDIOMA' }")
    try:
        proc = _powershell(script, 600)
    except Exception as exc:  # noqa: BLE001
        raise HTTPException(status_code=500, detail="Fallo la voz de Windows: " + str(exc))
    missing = [t for t, path in uniq.items() if not Path(path).exists()]
    if proc.returncode != 0 or missing:
        tail = (proc.stderr.strip().splitlines() or ["error desconocido"])[-1]
        raise HTTPException(status_code=500, detail="Fallo la voz de Windows: " + tail)
    note_lang = "" if "SIN_VOZ_IDIOMA" not in proc.stdout else " (no hay voz de Windows en ese idioma: uso la predeterminada)"

    for n, t in zip(notes, texts):
        n["wav"] = uniq[t] if t else ""
    out = OUT_DIR / f"canta_guia_{int(time.time())}.wav"
    job = work / "peticion.json"
    import json as _json
    job.write_text(_json.dumps({"bpm": req.bpm, "notes": notes, "style": req.style, "out": str(out)}, ensure_ascii=False), encoding="utf-8")
    _ensure_pyworld(py)
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    pr = subprocess.run([py, str(Path(__file__).with_name("sing_guide.py")), str(job)], capture_output=True, text=True,
                        encoding="utf-8", errors="replace", creationflags=flags, env=_hf_env(), timeout=1800)
    try:
        with open(Path.home() / "SongForge" / "canta.log", "a", encoding="utf-8") as log:
            log.write(proc.stdout + "\n" + (pr.stdout or "") + "\n" + (pr.stderr or "") + "\n")
    except OSError:
        pass
    if pr.returncode != 0 or not out.exists():
        lines = [l.strip() for l in (pr.stderr or "").splitlines() if l.strip()] or ["error desconocido"]
        raise HTTPException(status_code=500, detail="Fallo la voz guia: " + " | ".join(lines[-4:]))
    try:
        import shutil
        shutil.rmtree(work, ignore_errors=True)
    except Exception:  # noqa: BLE001
        pass
    return {"path": str(out), "note": note_lang}


class SttRequest(BaseModel):
    path: str
    lang: str = "es"
    prompt: str = ""


@app.post("/stt")
def stt(req: SttRequest):
    """Pasa una grabacion corta (wav) a texto con Whisper."""
    global _stt_proc, _stt_last
    import json as _json
    if not Path(req.path).exists():
        raise HTTPException(status_code=400, detail="No encuentro la grabacion")
    with _stt_lock:
        _stt_last = time.time()
        if _stt_proc is None or _stt_proc.poll() is not None:
            _stt_start()
        try:
            _stt_proc.stdin.write(_json.dumps({"path": req.path, "lang": req.lang, "prompt": req.prompt}) + "\n")
            _stt_proc.stdin.flush()
            line = _stt_proc.stdout.readline()
        except OSError:
            line = ""
        _stt_last = time.time()
    if not line:
        _stt_proc = None
        raise HTTPException(status_code=500, detail="El dictado se cerro. Revisa ~/SongForge/stt.log")
    reply = _json.loads(line)
    if "error" in reply:
        raise HTTPException(status_code=500, detail="Fallo el dictado: " + reply["error"])
    return {"text": reply.get("text", "")}


class MelodyRequest(BaseModel):
    path: str              # voz limpia (wav)
    bpm: float = 95.0
    lyrics: bool = True    # sacar tambien la letra con Whisper
    lang: str = "es"


@app.post("/melody")
def melody(req: MelodyRequest):
    """Pillo Canta: voz cantada -> notas (y letra repartida en silabas)."""
    global _stt_proc, _stt_last
    import json as _json
    from syllables import assign_lyrics
    cfg = read_config()
    py = cfg.get("seedvc_python", "")
    if not py or not Path(py).exists():
        raise HTTPException(status_code=500, detail="Hace falta el entorno de voz: ejecuta Instalar_Voz.bat")
    src = Path(req.path)
    if not src.exists():
        raise HTTPException(status_code=400, detail="No encuentro el audio de la voz")
    out = OUT_DIR / f"melodia_{int(time.time() * 1000)}.json"
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    pr = subprocess.run([py, str(Path(__file__).with_name("melody.py")), str(src), str(out), str(req.bpm)],
                        capture_output=True, text=True, encoding="utf-8", errors="replace",
                        creationflags=flags, env=_hf_env(), timeout=1800)
    if pr.returncode != 0 or not out.exists():
        lines = [l.strip() for l in (pr.stderr or "").splitlines() if l.strip()] or ["error desconocido"]
        raise HTTPException(status_code=500, detail="No pude sacar la melodia: " + " | ".join(lines[-3:]))
    data = _json.loads(out.read_text(encoding="utf-8"))
    notes = data.get("notes", [])
    text, note = "", ""
    if req.lyrics and notes:
        try:
            with _stt_lock:
                _stt_last = time.time()
                if _stt_proc is None or _stt_proc.poll() is not None:
                    _stt_start()
                _stt_proc.stdin.write(_json.dumps({"path": data["wav16"], "lang": req.lang, "words": True}) + "\n")
                _stt_proc.stdin.flush()
                line = _stt_proc.stdout.readline()
                _stt_last = time.time()
            reply = _json.loads(line) if line else {"error": "el dictado se cerro"}
            if "error" in reply:
                note = "No pude sacar la letra (" + reply["error"] + "): solo melodia."
            else:
                text = reply.get("text", "")
                assign_lyrics(notes, reply.get("words", []), 60.0 / max(30.0, req.bpm))
        except HTTPException as exc:
            note = "No pude sacar la letra (" + str(exc.detail) + "): solo melodia."
    for n in notes:
        n.setdefault("lyric", "la")
    try:
        out.unlink()
        Path(data["wav16"]).unlink()
    except OSError:
        pass
    return {"notes": notes, "text": text, "note": note}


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


def generate_cloud(req: GenerateRequest, path: Path) -> list:
    """Genera la cancion con ACE-Step en una GPU de Modal (lo prepara Instalar_Nube.bat)."""
    import json as _json
    cfg = read_config()
    py = cfg.get("seedvc_python", "")
    if cfg.get("cloud_ready", "") != "1" or not py or not Path(py).exists():
        raise RuntimeError("La nube no esta configurada: ejecuta Instalar_Nube.bat")
    payload = acestep_client.build_payload(req)
    job = path.with_suffix(".json")
    job.write_text(_json.dumps(payload), encoding="utf-8")
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    proc = subprocess.run([py, str(Path(__file__).with_name("cloud_song.py")), "call", str(job), str(path)],
                          capture_output=True, text=True, encoding="utf-8", errors="replace",
                          creationflags=flags, env=_hf_env(), timeout=40 * 60)
    try:
        with open(Path.home() / "SongForge" / "cloud_song.log", "a", encoding="utf-8") as log:
            log.write(proc.stdout + "\n" + proc.stderr + "\n")
    except OSError:
        pass
    try:
        job.unlink()
    except OSError:
        pass
    if proc.returncode != 0 or not path.exists():
        tail = ([ln for ln in (proc.stderr or "").splitlines() if ln.strip()] or ["error desconocido"])[-1]
        raise RuntimeError("Fallo la nube: " + tail[:300])
    second = path.with_name(path.stem + "_2" + path.suffix)
    return [path] + ([second] if second.exists() else [])


@app.post("/generate")
def generate(req: GenerateRequest):
    path = OUT_DIR / f"song_{int(time.time())}.wav"
    try:
        if req.cloud and BACKEND != "test":
            paths = generate_cloud(req, path)
        else:
            paths = generate_audio(req, path)
    except Exception as exc:  # el plugin muestra este mensaje en su barra de estado
        raise HTTPException(status_code=500, detail=str(exc))
    paths = [str(p) for p in (paths or [path])]
    return {"path": paths[0], "paths": paths}


if __name__ == "__main__":
    uvicorn.run(app, host=HOST, port=PORT)
