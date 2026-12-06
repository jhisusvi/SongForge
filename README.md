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

## 3. Probar el circuito sin IA

Para comprobar solo el plugin, enciende el servidor en modo prueba:

```powershell
$env:SONGFORGE_BACKEND="test"
python server.py
```

Abre `SongForge.exe`, pulsa **Generar** (aparece "Listo: song_xxx.wav") y **Reproducir** (se oye un tono de 440 Hz). Arrastra la barra azul a FL Studio.

Los WAV se guardan en `C:\Users\<tu usuario>\SongForge\output`.

## 4. Conectar la IA real (ACE-Step 1.5)

ACE-Step se instala aparte y expone una API en `http://127.0.0.1:8001`. `server.py` la usa por defecto.

1. **Instalar** (PowerShell, en una carpeta fuera de SongForge):

   ```powershell
   powershell -ExecutionPolicy ByPass -c "irm https://astral.sh/uv/install.ps1 | iex"
   git clone https://github.com/ACE-Step/ACE-Step-1.5.git
   cd ACE-Step-1.5
   uv sync
   ```

   Cierra y abre la terminal si `uv` no se reconoce.

2. **Comprobar que tu GPU funciona** con su interfaz web (los modelos se descargan solos la primera vez, son varios GB):

   ```powershell
   uv run acestep
   ```

   Abre http://localhost:7860 y genera una canción corta.

3. **Encender la API de ACE-Step** (cierra antes la interfaz web con Ctrl+C):

   ```powershell
   uv run acestep-api
   ```

4. **Encender el servidor de SongForge** (otra terminal, sin `SONGFORGE_BACKEND`):

   ```powershell
   cd SongForge\server
   .venv\Scripts\activate
   python server.py
   ```

5. En el plugin, pulsa **Generar**. La primera vez tarda más porque carga los modelos.

### Opciones del servidor (variables de entorno)

| Variable | Por defecto | Para qué sirve |
|---|---|---|
| `SONGFORGE_BACKEND` | `acestep` | `test` genera un tono de prueba |
| `SONGFORGE_LANG` | `es` | idioma de la voz (en, es, pt...) |
| `SONGFORGE_THINKING` | `0` | `1` usa el modelo de lenguaje de ACE-Step (mejor calidad, más VRAM) |
| `ACESTEP_URL` | `http://127.0.0.1:8001` | dirección de la API de ACE-Step |

## Panel "Más opciones" del plugin

Pulsa **Mas opciones** en la ventana del plugin. Qué hace cada una al hablar con ACE-Step:

| Opción | Qué hace realmente |
|---|---|
| Excluir estilos | Añade "no ..." al texto del estilo. **Experimental**: ACE-Step no tiene un parámetro de exclusión y puede ignorarlo. |
| Otras opciones | Texto libre que se añade al estilo (bpm, instrumentos, ambiente...). |
| Voz (Hombre/Mujer) | Añade "male vocals" / "female vocals" al estilo. |
| Duración automática | Sin Max Mode usa 90 s. Con Max Mode la decide el modelo de lenguaje. |
| Max Mode | Activa el modelo de lenguaje de ACE-Step (mejor planificación, más lento, más VRAM). |
| Rareza | Con Max Mode: temperatura del modelo de lenguaje. |
| Influencia del estilo | Con Max Mode: fuerza de guía del modelo de lenguaje. |

No incluidas todavía (necesitan más trabajo): influencia del audio (requiere subir un audio, ACE-Step lo llama *cover*), variedad y personalizar (equivale a entrenar un LoRA con tus canciones).

## Arranque automatico (sin abrir ventanas negras)

1. Doble clic en `Instalar_Autoarranque.bat` (una sola vez). Guarda la ruta de este proyecto y la de ACE-Step en `%USERPROFILE%\SongForge\config.ini`.
2. Desde ese momento, al abrir el plugin en FL Studio se encienden solos el servidor de SongForge y ACE-Step, sin ventanas.
3. Al cerrar el ultimo SongForge, el servidor y ACE-Step se apagan solos (a los ~10 s).

Registros por si algo falla: `%USERPROFILE%\SongForge\server.log` y `acestep.log`.
Si ya los tienes encendidos a mano, el plugin los detecta y no los duplica.

### v30
- Pillo Key ahora manda la tonalidad automaticamente a todos los Pillo Tune abiertos (al detectar o cambiarla a mano).
- Las ventanas de plugins, piano roll y voces se quedan por encima de Pillo al hacer clic en otro lugar (no tapan otros programas).

### v31
- Playlist: arrastrar sobre el audio (o las notas) de un canal lo mueve adelante/atras sin Shift. Ctrl+arrastrar, o arrastrar fuera del audio, selecciona un rango. Un clic sin arrastrar sigue colocando el cursor.

### v31.1
- Arreglado: "Cadena de voz para grabar" chocaba con el id del filtro de graves y no cargaba los plugins.

### v32
- Boton "Perfiles" junto a Guardar cambios: perfiles de artista (voz activa, armonias, mezcla y cadena de efectos del canal). Se pueden crear todos los que quieras, aplicarlos, actualizarlos y borrarlos. Se guardan en ~/SongForge/artists.

### v33
- Perfiles: foto del artista (menu del perfil > Poner o cambiar la foto). Se ve junto al boton y en la lista.

### v34
- Generar cancion: nuevo selector "Artista". Al elegir un perfil, se separa la voz y se cambia a la voz de ese artista (y deja activas sus armonias).

### v35
- Auto mezcla: anade efectos propios de Pillo segun el canal (Gate+Vocal en voces, Vocal en coros, Tape en bateria/bajo/otros), crea automatizaciones de volumen (nivelado de voz, coros mas fuertes en las partes fuertes, bajar acompanamiento cuando canta la voz) y da sugerencias para automatizaciones personalizadas. No toca canales que ya tienen automatizacion.

### v36
- Piano roll estilo FL Studio: herramientas Dibujar, Pintar, Borrar, Cortar, Silenciar, Seleccionar y Zoom; Iman (snap) on/off; sello de acordes; nombre de la nota dentro de cada nota; notas silenciadas (se guardan en el proyecto); notas en azul claro.

### v37
- Piano roll: barra de herramientas con iconos como FL Studio, vista general de notas sobre la linea de tiempo, zoom horizontal con la rueda sobre la linea de tiempo, cuadrito de zoom vertical (rueda), barra de titulo propia con el logo: doble clic en el logo = importar/exportar MIDI de ese piano roll.

### v38
- Ventanas de plugins, piano roll y voces: ahora pertenecen a la ventana principal (no se quedan abiertas sobre otros programas ni se esconden detras de Pillo).
- Piano roll: logo y titulo a la izquierda y las herramientas en la misma fila, despues del titulo.

### v39
- Piano roll: Importar/Exportar MIDI en el menu de la llave; "Sonido del canal" para subir/bajar octavas o semitonos al reproducir (se guarda en el proyecto).
- Los plugins ahora reciben el tempo y la posicion del proyecto (como en un DAW), para que Vital sincronice igual que en FL Studio.

### v40
- Playlist: boton "Seleccionar tramo" (activado: arrastrar sobre una onda marca un tramo; apagado: arrastrar mueve el audio).

### v41
- Grabacion de voz sin cortes: el microfono pasa por una cola sin bloqueos al hilo de audio (antes se perdian trozos cuando la pantalla se redibujaba).
- Al grabar sin canal armado, se arma el canal seleccionado (antes siempre el primero). Aviso si la entrada es "Mezcla estereo" y mensaje con los canales donde graba.
- Pillo Vocal: limitador suave para que la voz no recorte.

### v42
- Grabacion: compensacion automatica de latencia (la voz queda alineada con el instrumental) y la barra de estado indica los ms compensados.
