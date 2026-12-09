"""Entrenar una voz en la nube (Modal) para Pillo Studio.

Lo lanza server.py con:  python -m modal run cloud_train.py --name X --dataset CARPETA --steps N --singing --out CARPETA_RUNS
1. Sube los clips de la voz a un volumen de Modal.
2. Entrena con Seed-VC en una GPU A100 (se paga por segundo; Modal regala credito cada mes).
3. Descarga el modelo entrenado a la carpeta runs de tu Seed-VC local, donde Pillo Studio lo encuentra
   igual que si hubiera entrenado en tu PC.
La cuenta se configura una vez con Instalar_Nube.bat.
"""
import re
import sys
from pathlib import Path

import modal

GPU = "A100"
app = modal.App("pillo-voces")

image = (
    modal.Image.debian_slim(python_version="3.11")  # Modal 1.7+ ya no acepta 3.10
    .apt_install("git", "ffmpeg", "libsndfile1")
    .pip_install("torch", "torchvision", "torchaudio", index_url="https://download.pytorch.org/whl/cu121")
    .run_commands(
        "git clone --depth 1 https://github.com/Plachtaa/seed-vc /seedvc",
        "grep -v -i -E '^(--|torch|#|resemblyzer|webrtcvad)' /seedvc/requirements.txt > /tmp/req.txt",
        "pip install -r /tmp/req.txt",
        "pip install webrtcvad-wheels soundfile && pip install --no-deps resemblyzer",
        # Algunas dependencias cambian torch por otra version; se vuelve a poner el trio a juego
        "pip install --force-reinstall torch==2.4.0 torchvision==0.19.0 torchaudio==2.4.0 --index-url https://download.pytorch.org/whl/cu121",
        # Seed-VC instala un protobuf viejo que rompe a Modal dentro del contenedor
        "pip install -U 'protobuf>=4.25,<6'",
    )
    .env({"HF_HUB_DISABLE_XET": "1", "PYTHONUNBUFFERED": "1"})
)

data = modal.Volume.from_name("pillo-voces", create_if_missing=True)
hf_cache = modal.Volume.from_name("pillo-hf-cache", create_if_missing=True)


@app.function(image=image, gpu=GPU, timeout=4 * 3600,
              volumes={"/data": data, "/root/.cache/huggingface": hf_cache})
def train(name: str, steps: int, singing: bool, batch: int = 4):
    import shutil
    import subprocess

    presets = Path("/seedvc/configs/presets")
    pattern = "*whisper_base_f0_44k*.yml" if singing else "*xlsr_tiny*.yml"
    found = sorted(presets.glob(pattern))
    if not found:
        raise RuntimeError("No encuentro la configuracion de entrenamiento de Seed-VC")
    data.reload()
    dataset = Path("/data") / name / "dataset"
    cmd = [sys.executable, "train.py", "--config", str(found[0]), "--dataset-dir", str(dataset), "--run-name", name,
           "--batch-size", str(batch), "--max-steps", str(steps), "--max-epochs", "1000",
           "--save-every", str(max(100, min(500, steps // 2))), "--num-workers", "2"]
    print("Entrenando en la nube:", " ".join(cmd), flush=True)
    proc = subprocess.Popen(cmd, cwd="/seedvc", stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)
    for line in proc.stdout:
        print(line.rstrip(), flush=True)          # Modal lo manda a tu PC; Pillo Studio lee los pasos de aqui
    code = proc.wait()
    hf_cache.commit()
    if code != 0:
        raise RuntimeError(f"Seed-VC termino con error ({code})")

    run = Path("/seedvc/runs") / name
    pths = list(run.glob("*.pth"))
    if not pths:
        raise RuntimeError("El entrenamiento no dejo ningun modelo")
    final = [p for p in pths if p.name.startswith("ft_model")]
    def step_of(p):
        m = re.findall(r"(\d+)", p.stem)
        return int(m[-1]) if m else 0
    best = final[0] if final else max(pths, key=step_of)
    out = Path("/data") / name / "run"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    shutil.copy2(best, out / best.name)
    for y in run.glob("*.yml"):
        shutil.copy2(y, out / y.name)
    data.commit()
    return [best.name] + [y.name for y in run.glob("*.yml")]


@app.local_entrypoint()
def main(name: str, dataset: str, out: str, steps: int = 1000, singing: bool = True):
    src = Path(dataset)
    files = [p for p in src.rglob("*") if p.is_file()]
    if not files:
        raise SystemExit("No hay audios en " + dataset)
    print(f"Subiendo {len(files)} audios a la nube...", flush=True)
    try:
        data.remove_file(f"/{name}", recursive=True)
    except Exception:
        pass
    with data.batch_upload(force=True) as up:
        up.put_directory(str(src), f"/{name}/dataset")

    print(f"Entrenando en una GPU {GPU} ({steps} pasos)...", flush=True)
    names = train.remote(name, steps, singing)

    dest = Path(out)
    dest.mkdir(parents=True, exist_ok=True)
    for fname in names:
        print("Descargando", fname, "...", flush=True)
        with open(dest / fname, "wb") as f:
            for chunk in data.read_file(f"/{name}/run/{fname}"):
                f.write(chunk)
    try:
        data.remove_file(f"/{name}", recursive=True)   # no dejamos tus audios en la nube
    except Exception:
        pass
    print("Listo: modelo guardado en", dest, flush=True)
