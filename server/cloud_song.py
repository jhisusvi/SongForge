"""Generar canciones en la nube (Modal) con ACE-Step 1.5 para Pillo Studio.

Dos usos:
  python -m modal deploy cloud_song.py           -> lo hace Instalar_Nube.bat una vez (sube la app a tu cuenta de Modal)
  python cloud_song.py call TRABAJO.json SALIDA.wav  -> lo hace server.py en cada cancion

En la nube, ACE-Step 1.5 corre en una GPU L40S con su API (la misma que en tu PC), asi que la cancion sale igual
pero mas rapido. Los modelos se guardan en un volumen de Modal: solo se descargan la primera vez.
Despues de generar, la GPU se queda encendida 5 minutos por si pides otra (luego se apaga y deja de cobrar).
"""
import json
import sys
import time
from pathlib import Path

import modal

APP_NAME = "pillo-canciones"
GPU = "L40S"
REPO = "/root/ACE-Step-1.5"

image = (
    modal.Image.debian_slim(python_version="3.11")
    .apt_install("git", "ffmpeg", "libsndfile1", "curl")
    .pip_install("uv")
    .run_commands(
        f"git clone --depth 1 https://github.com/ACE-Step/ACE-Step-1.5.git {REPO}",
        f"cd {REPO} && uv sync",
    )
    .env({"HF_HOME": "/cache/hf", "HF_HUB_DISABLE_XET": "1", "PYTHONUNBUFFERED": "1"})
)
cache = modal.Volume.from_name("pillo-acestep-cache", create_if_missing=True)
app = modal.App(APP_NAME)


@app.cls(image=image, gpu=GPU, volumes={"/cache": cache}, timeout=40 * 60, scaledown_window=300)
class AceStep:
    @modal.enter()
    def start(self):
        import os
        import subprocess
        import urllib.request
        # los modelos de ACE-Step se guardan dentro del repo: los llevamos al volumen para no descargarlos cada vez
        ck = Path(REPO) / "checkpoints"
        store = Path("/cache/checkpoints")
        store.mkdir(parents=True, exist_ok=True)
        if ck.exists() and not ck.is_symlink():
            subprocess.run(["bash", "-lc", f"cp -rn {ck}/. {store}/ 2>/dev/null; rm -rf {ck}"])
        if not ck.exists():
            ck.symlink_to(store)
        self.proc = subprocess.Popen(["uv", "run", "acestep-api"], cwd=REPO, env=dict(os.environ))
        deadline = time.time() + 30 * 60
        while time.time() < deadline:
            try:
                with urllib.request.urlopen("http://127.0.0.1:8001/health", timeout=3):
                    break
            except Exception:
                time.sleep(3)
        cache.commit()

    @modal.method()
    def generate(self, payload: dict, ref_audio: bytes = b"", ref_name: str = "") -> list:
        import urllib.request
        if ref_audio:
            ref = Path("/tmp") / ("ref_" + (ref_name or "audio.wav"))
            ref.write_bytes(ref_audio)
            payload["reference_audio_path"] = str(ref)

        def post(path, body, timeout=60):
            req = urllib.request.Request("http://127.0.0.1:8001" + path, data=json.dumps(body).encode(),
                                         headers={"Content-Type": "application/json"}, method="POST")
            with urllib.request.urlopen(req, timeout=timeout) as r:
                return json.loads(r.read().decode())

        task = post("/release_task", payload)["data"]["task_id"]
        deadline = time.time() + 30 * 60
        while time.time() < deadline:
            time.sleep(2)
            item = post("/query_result", {"task_id_list": [task]})["data"][0]
            if item.get("status") == 1:
                out = []
                for res in json.loads(item["result"]):
                    with urllib.request.urlopen("http://127.0.0.1:8001" + res["file"], timeout=300) as a:
                        out.append(a.read())
                cache.commit()
                return out
            if item.get("status") == 2:
                raise RuntimeError("ACE-Step no pudo generar la cancion: " + str(item.get("result"))[:300])
        raise RuntimeError("Tiempo agotado esperando a ACE-Step en la nube")


def call(job: str, out: str):
    payload = json.loads(Path(job).read_text(encoding="utf-8"))
    ref_bytes, ref_name = b"", ""
    ref = payload.pop("reference_audio_path", "")
    if ref and Path(ref).exists():
        ref_bytes, ref_name = Path(ref).read_bytes(), Path(ref).name      # el audio de referencia viaja con la peticion
    cls = modal.Cls.from_name(APP_NAME, "AceStep")
    datas = cls().generate.remote(payload, ref_bytes, ref_name)
    dest = Path(out)
    for k, data in enumerate(datas):
        p = dest if k == 0 else dest.with_name(dest.stem + f"_{k + 1}" + dest.suffix)
        p.write_bytes(data)
        print("Cancion guardada en", p)


if __name__ == "__main__":
    if len(sys.argv) >= 4 and sys.argv[1] == "call":
        call(sys.argv[2], sys.argv[3])
    else:
        print(__doc__)
