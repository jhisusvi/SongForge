@echo off
chcp 65001 >nul
title Instalar el cerebro de Jhivi (modelo de lenguaje local)
echo.
echo Jhivi usara Ollama (un programa gratuito que corre modelos de IA en tu PC).
echo.
where ollama >nul 2>nul
if errorlevel 1 (
  echo Ollama no esta instalado. Se va a abrir su pagina de descarga:
  echo   1. Descarga e instala "Ollama for Windows" (OllamaSetup.exe).
  echo   2. Cuando termine, vuelve a ejecutar este archivo.
  start "" https://ollama.com/download/windows
  pause
  exit /b 1
)
set "MODEL=qwen2.5:3b"
echo Descargando el modelo %MODEL% (unos 2 GB, solo la primera vez)...
ollama pull %MODEL%
if errorlevel 1 (
  echo.
  echo No se pudo descargar el modelo. Comprueba tu internet y mandame una captura.
  pause
  exit /b 1
)
set "CFG=%USERPROFILE%\SongForge\config.ini"
if not exist "%USERPROFILE%\SongForge" mkdir "%USERPROFILE%\SongForge"
if exist "%CFG%" (
  findstr /v /b "llm_model=" "%CFG%" > "%CFG%.tmp"
  move /y "%CFG%.tmp" "%CFG%" >nul
)
>>"%CFG%" echo llm_model=%MODEL%
echo.
echo Listo. Abre Pillo Studio, pulsa a Jhivi y escribe con tus palabras, por ejemplo:
echo   "la voz se oye muy tapada, arreglala un poco"
echo   "ponme la bateria a la izquierda y mas fuerte"
echo   "separa la cancion y sacame las notas del bajo"
echo.
echo Si quieres un modelo mas listo (necesita mas memoria de la tarjeta grafica):
echo   ollama pull qwen2.5:7b   y cambia llm_model=qwen2.5:7b en %CFG%
pause
