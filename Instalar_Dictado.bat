@echo off
chcp 65001 >nul
title Instalar el dictado de Jhivi (Whisper)
echo.
echo Instalando el dictado de Jhivi (voz a texto con Whisper, en tu PC)...
echo Se instala en el mismo Python de ACE-Step (ya tiene torch con tu GPU).
echo.
set "CFG=%USERPROFILE%\SongForge\config.ini"
if not exist "%CFG%" (
  echo No encuentro %CFG%. Ejecuta primero Instalar_Autoarranque.bat.
  pause
  exit /b 1
)
set "ACE="
for /f "tokens=1,* delims==" %%A in ('findstr /b "acestep_dir=" "%CFG%"') do set "ACE=%%B"
set "PY="
for %%P in ("%ACE%\.venv\Scripts\python.exe" "%ACE%\venv\Scripts\python.exe" "%ACE%\python_embeded\python.exe" "%ACE%\python_embedded\python.exe") do (
  if not defined PY if exist %%P set "PY=%%~P"
)
if not defined PY (
  echo No encuentro el Python de ACE-Step dentro de:
  echo   %ACE%
  echo Busque .venv, venv y python_embeded. Mandame una captura de esa carpeta.
  pause
  exit /b 1
)
echo Usando: %PY%
"%PY%" -c "import torch; print('torch', torch.__version__, '- GPU:', torch.cuda.is_available())"
if errorlevel 1 (
  echo Ese Python no tiene torch. Mandame una captura de esta ventana.
  pause
  exit /b 1
)
set "USEUV=0"
where uv >nul 2>nul && set "USEUV=1"
if "%USEUV%"=="0" "%PY%" -m pip --version >nul 2>nul || "%PY%" -m ensurepip --upgrade >nul 2>nul

echo.
echo Instalando Whisper...
call :inst --no-deps openai-whisper
call :inst tiktoken more-itertools numba
echo.
echo Comprobando e instalando el modelo (la primera vez descarga unos 460 MB)...
"%PY%" -c "import whisper, torch; whisper.load_model('small', device='cuda' if torch.cuda.is_available() else 'cpu'); print('Dictado OK')"
if errorlevel 1 (
  echo.
  echo Algo fallo. Mandame una captura de esta ventana y lo arreglo.
  pause
  exit /b 1
)
findstr /v /b "stt_python=" "%CFG%" > "%CFG%.tmp"
move /y "%CFG%.tmp" "%CFG%" >nul
>>"%CFG%" echo stt_python=%PY%
echo.
echo Listo. Cierra Pillo Studio y FL Studio un momento (para reiniciar el servidor)
echo y vuelve a abrir Pillo Studio. En el chat de Jhivi pulsa el boton Mic para hablarle.
pause
exit /b 0

:inst
if "%USEUV%"=="1" (
  uv pip install --python "%PY%" %*
) else (
  "%PY%" -m pip install %*
)
exit /b 0
