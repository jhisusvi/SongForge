"""Cliente minimo para la API REST de ACE-Step 1.5 (solo libreria estandar).

Flujo documentado por ACE-Step:
  1. POST /release_task      -> devuelve un task_id
  2. POST /query_result      -> se consulta hasta que status sea 1 (ok) o 2 (error)
  3. GET  /v1/audio?path=... -> descarga del audio generado
"""
import json
import os
import time
import urllib.error
import urllib.request
from pathlib import Path

ACESTEP_URL = os.environ.get("ACESTEP_URL", "http://127.0.0.1:8001")
LANGUAGE = os.environ.get("SONGFORGE_LANG", "es")  # idioma de la voz
THINKING = os.environ.get("SONGFORGE_THINKING", "0") == "1"  # usar el LM de ACE-Step
POLL_SECONDS = 2
TIMEOUT_SECONDS = 20 * 60  # la primera generacion carga modelos y puede tardar


def _post_json(path: str, payload: dict, timeout: int = 30) -> dict:
    request = urllib.request.Request(
        ACESTEP_URL + path,
        data=json.dumps(payload).encode("utf-8"),
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    with urllib.request.urlopen(request, timeout=timeout) as response:
        return json.loads(response.read().decode("utf-8"))


AUTO_DURATION_SECONDS = 90  # duracion si eliges "Automatica" y no se usa el modelo de lenguaje


_ES = {"el", "la", "los", "las", "de", "que", "y", "en", "un", "una", "me", "te", "mi", "tu", "no", "por", "con", "es", "se", "lo", "yo", "tú", "amor", "te", "para", "como", "pero"}
_EN = {"the", "and", "you", "i", "me", "my", "your", "to", "in", "of", "is", "it", "that", "love", "with", "for", "this", "but", "on", "we"}


def detect_language(lyrics: str) -> str:
    """Elige es/en segun la letra (si no se puede saber, el idioma por defecto)."""
    words = [w.strip(".,;:!?¡¿()\"'").lower() for w in (lyrics or "").split()]
    es = sum(w in _ES for w in words)
    en = sum(w in _EN for w in words)
    if any(c in (lyrics or "") for c in "áéíóúñ¿¡"):
        return "es"
    if en >= 3 and en > es * 1.5:
        return "en"
    return LANGUAGE


def prepare_lyrics(lyrics: str) -> str:
    """ACE-Step sigue mucho mejor la letra si tiene etiquetas de estructura.
    Si el usuario no puso ninguna, se anaden [Verse]/[Chorus] por bloques (separados por linea en blanco)."""
    text = (lyrics or "").strip()
    if not text or "[" in text:
        return text
    blocks = [b.strip() for b in text.replace("\r", "").split("\n\n") if b.strip()]
    if len(blocks) < 2:
        return "[Verse]\n" + text
    seen: dict = {}
    for b in blocks:
        seen[b] = seen.get(b, 0) + 1
    out, verse = [], 0
    for b in blocks:
        if seen[b] > 1:
            tag = "[Chorus]"
        else:
            verse += 1
            tag = "[Verse]" if verse < 3 else "[Bridge]"
        out.append(tag + "\n" + b)
    return "\n\n".join(out)


def build_payload(req) -> dict:
    """Traduce las opciones del plugin (estilo Suno) a parametros de ACE-Step.

    - Voz hombre/mujer, "otras opciones" y "excluir estilos" se anaden al texto del estilo
      (ACE-Step no tiene un parametro propio para ellos).
    - Max Mode activa el modelo de lenguaje (thinking). Solo con el, "rareza" y
      "influencia del estilo" cambian algo: se traducen a lm_temperature y lm_cfg_scale.
    """
    parts = []
    # la voz va PRIMERO y repetida: asi ACE-Step la respeta mucho mas que al final del texto
    if req.vocal_gender == "male":
        parts.append("male vocals, male singer, deep masculine voice")
    elif req.vocal_gender == "female":
        parts.append("female vocals, female singer, woman's voice")
    parts.append((req.style or "").strip() or "pop")
    if req.other.strip():
        parts.append(req.other.strip())
    thinking_pre = THINKING or req.max_mode or bool(getattr(req, "sample_query", ""))
    if req.exclude.strip() and not thinking_pre:
        parts.append("no " + req.exclude.strip())  # sin modelo de lenguaje no hay negativo: se intenta en el texto

    instrumental = getattr(req, "instrumental", False) or not (req.lyrics or "").strip()
    if instrumental:
        parts.append("instrumental, no vocals")
    thinking = thinking_pre
    payload = {
        "prompt": ", ".join(parts),
        "lyrics": "[Instrumental]" if instrumental else prepare_lyrics(req.lyrics),
        "audio_format": "wav",
        "vocal_language": detect_language(req.lyrics),
        "thinking": thinking,
        "batch_size": max(1, min(2, int(getattr(req, "versions", 1) or 1))),
        "inference_steps": 8,  # valor recomendado para los modelos turbo
    }

    if not req.auto_duration:
        payload["audio_duration"] = req.duration
    elif not thinking:
        payload["audio_duration"] = AUTO_DURATION_SECONDS
    # con auto + modelo de lenguaje no se envia duracion: la decide la IA

    if thinking:
        payload["lm_temperature"] = round(0.5 + req.weirdness / 100 * 0.9, 2)
        payload["lm_cfg_scale"] = round(1.0 + req.style_influence / 100 * 3.0, 2)
        payload["lm_top_p"] = round(0.8 + getattr(req, "variety", 50.0) / 100 * 0.18, 3)
        if req.exclude.strip():
            payload["lm_negative_prompt"] = req.exclude.strip()

    # modo Sencillo: ACE-Step escribe estilo, letra y datos a partir de la descripcion (como el modo simple de Suno)
    query = (getattr(req, "sample_query", "") or "").strip()
    if query:
        payload["sample_mode"] = True
        payload["sample_query"] = query
        payload["vocal_language"] = detect_language(query) if len(query.split()) > 3 else LANGUAGE
        if not (req.lyrics or "").strip() and not getattr(req, "instrumental", False):
            payload.pop("lyrics", None)
            payload["prompt"] = ", ".join(p for p in parts if p != "instrumental, no vocals") if (req.style or "").strip() else ""

    # audio de referencia: toma el estilo y el sonido de esa cancion
    ref = (getattr(req, "reference_audio", "") or "").strip()
    if ref:
        payload["reference_audio_path"] = ref
        payload["audio_cover_strength"] = 0.35

    return payload


def generate(req, out_path: Path) -> None:
    """Genera una cancion con ACE-Step y la guarda como WAV en out_path."""
    payload = build_payload(req)
    try:
        created = _post_json("/release_task", payload)
        task_id = created["data"]["task_id"]

        deadline = time.time() + TIMEOUT_SECONDS
        while time.time() < deadline:
            time.sleep(POLL_SECONDS)
            reply = _post_json("/query_result", {"task_id_list": [task_id]})
            item = reply["data"][0]
            status = item.get("status")

            if status == 1:
                results = json.loads(item["result"])
                paths = []
                for k, res in enumerate(results):
                    dest = out_path if k == 0 else out_path.with_name(out_path.stem + f"_{k + 1}" + out_path.suffix)
                    with urllib.request.urlopen(ACESTEP_URL + res["file"], timeout=120) as audio:
                        dest.write_bytes(audio.read())
                    paths.append(dest)
                return paths
            if status == 2:
                raise RuntimeError("ACE-Step no pudo generar la cancion: " + str(item.get("result")))

        raise RuntimeError("Tiempo agotado esperando a ACE-Step.")

    except urllib.error.HTTPError as exc:
        detail = exc.read().decode("utf-8", errors="replace")[:300]
        raise RuntimeError(f"ACE-Step respondio con error {exc.code}: {detail}") from exc
    except urllib.error.URLError as exc:
        raise RuntimeError(
            f"No hay conexion con ACE-Step en {ACESTEP_URL}. Esta encendido?"
        ) from exc
