@echo off
chcp 65001 >nul
title Instalar el separador de pistas (Demucs)
echo.
echo Instalando el separador de pistas (voz / bateria / bajo / otros)...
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
echo Instalando demucs...
call :inst --no-deps demucs
call :inst julius einops soundfile pyyaml tqdm openunmix
call :inst lameenc
echo.
echo Comprobando e instalando el modelo (la primera vez descarga unos 80 MB)...
"%PY%" -c "from demucs.pretrained import get_model; from demucs.apply import apply_model; import soundfile; get_model('htdemucs'); print('Separador OK')"
if errorlevel 1 (
  echo.
  echo Algo fallo. Mandame una captura de esta ventana y lo arreglo.
  pause
  exit /b 1
)
findstr /v /b "demucs_python=" "%CFG%" > "%CFG%.tmp"
move /y "%CFG%.tmp" "%CFG%" >nul
>>"%CFG%" echo demucs_python=%PY%
echo.
echo Listo. Cierra Pillo Studio y FL Studio un momento (para reiniciar el servidor)
echo y vuelve a abrir Pillo Studio. Menu FX de un canal ^> "Separar en pistas".
pause
exit /b 0

:inst
if "%USEUV%"=="1" (
  uv pip install --python "%PY%" %*
) else (
  "%PY%" -m pip install %*
)
exit /b 0
