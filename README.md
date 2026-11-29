# SongForge (v0.1, esqueleto)

Plugin VST3 personal para FL Studio con IA local.

- **Plugin (C++ / JUCE):** interfaz con estilo, letra y duración. Pide la canción al servidor local, la reproduce y te deja arrastrar el WAV a la playlist de FL Studio.
- **Servidor (Python):** `server/server.py`. Por ahora genera un tono de prueba; después se conecta a ACE-Step.

## Requisitos (Windows 11)

1. **Visual Studio 2022 Community** con la carga de trabajo "Desarrollo para el escritorio con C++" (incluye CMake).
2. **Git**.
3. **Python 3.11 o 3.12**.

## 1. Compilar el plugin

Abre "Developer PowerShell for VS 2022" en esta carpeta:

```powershell
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
```

La primera vez descarga JUCE y tarda unos minutos. Resultado:

- `build\SongForge_artefacts\Release\VST3\SongForge.vst3`
- `build\SongForge_artefacts\Release\Standalone\SongForge.exe` (para probar sin FL Studio)

Para usarlo en FL Studio, copia la carpeta `SongForge.vst3` a `C:\Program Files\Common Files\VST3\` y en FL Studio ve a *Options > Manage plugins > Find installed plugins*.

### Alternativa: compilar en GitHub (sin instalar Visual Studio)

El proyecto incluye `.github/workflows/build.yml`. GitHub compila el plugin en la nube:

```powershell
git init
git add .
git commit -m "primer commit"
git branch -M main
git remote add origin https://github.com/TU_USUARIO/SongForge.git
git push -u origin main
```

Crea antes el repositorio vacío (privado) en github.com. Luego entra en la pestaña **Actions**, abre la ejecución y descarga el artefacto **SongForge-windows**. Si falla, copia el registro del error.

## 2. Encender el servidor

```powershell
cd server
py -m venv .venv
.venv\Scripts\activate
pip install -r requirements.txt
python server.py
```

Déjalo abierto mientras usas el plugin. Escucha solo en `127.0.0.1:8765`.

## 3. Probar

Abre `SongForge.exe`, pulsa **Generar**: debe aparecer "Listo: song_xxx.wav". Pulsa **Reproducir** (se oye un tono de 440 Hz) y arrastra la barra azul a un explorador de archivos o a FL Studio.

Los WAV se guardan en `C:\Users\<tu usuario>\SongForge\output`.

## Siguiente paso

Conectar ACE-Step en `generate_audio()` de `server/server.py`.
