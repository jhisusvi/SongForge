@echo off
chcp 65001 >nul
title Instalar la separacion de voz limpia (Roformer)
echo.
echo Instala "Voz limpia para entrenar": separa la voz con modelos Roformer,
echo quita coros y quita reverb/eco. Va en su propio entorno (no toca ACE-Step ni Seed-VC).
echo La primera vez descarga unos 3-4 GB (Python, torch y 3 modelos). Ten paciencia.
echo.
set "CFG=%USERPROFILE%\SongForge\config.ini"
if not exist "%CFG%" (
  echo No encuentro %CFG%. Ejecuta primero Instalar_Autoarranque.bat.
  pause
  exit /b 1
)
set "VENV=%USERPROFILE%\SongForge\vozlimpia-venv"
set "PY=%VENV%\Scripts\python.exe"
if exist "%PY%" goto :deps

rem --- Python base: el mismo que usa el entorno de voz (Seed-VC), o uv, o py ---
set "BASE="
set "SVCFG=%USERPROFILE%\SongForge\seedvc-venv\pyvenv.cfg"
if exist "%SVCFG%" (
  for /f "tokens=1,* delims==" %%A in ('findstr /b /c:"home" "%SVCFG%"') do set "BASE=%%B"
)
if defined BASE for /f "tokens=* delims= " %%X in ("%BASE%") do set "BASE=%%X"
if defined BASE if exist "%BASE%\python.exe" (
  echo Creando el entorno con %BASE%\python.exe
  "%BASE%\python.exe" -m venv "%VENV%"
)
if not exist "%PY%" (
  where uv >nul 2>nul && uv venv --python 3.11 "%VENV%"
)
if not exist "%PY%" (
  where py >nul 2>nul && py -3.11 -m venv "%VENV%"
)
if not exist "%PY%" (
  echo No pude crear el entorno de Python. Mandame una captura de esta ventana.
  pause
  exit /b 1
)
"%PY%" -m ensurepip --upgrade >nul 2>nul

:deps
echo.
echo Instalando torch para tu GPU (RTX serie 50: CUDA 12.8)...
"%PY%" -m pip install --upgrade pip >nul
"%PY%" -m pip install torch torchaudio --index-url https://download.pytorch.org/whl/cu128
if errorlevel 1 (
  echo Fallo la instalacion de torch. Mandame una captura.
  pause
  exit /b 1
)
echo.
echo Instalando el separador (audio-separator)...
"%PY%" -m pip install "audio-separator[gpu]" audioread
if errorlevel 1 (
  echo Fallo la instalacion del separador. Mandame una captura.
  pause
  exit /b 1
)
rem audio-separator puede cambiar torch por uno sin GPU: se vuelve a poner el de CUDA
"%PY%" -m pip install --force-reinstall --no-deps torch torchvision torchaudio --index-url https://download.pytorch.org/whl/cu128
echo.
echo Descargando los 3 modelos (voz, coros, reverb)...
"%PY%" -c "import torch,os; from audio_separator.separator import Separator; d=os.path.join(os.path.expanduser('~'),'SongForge','modelos_separador'); s=Separator(model_file_dir=d, log_level=30); [s.load_model(m) for m in ('vocals_mel_band_roformer.ckpt','mel_band_roformer_karaoke_aufr33_viperx_sdr_10.1956.ckpt','dereverb_mel_band_roformer_anvuew_sdr_19.1729.ckpt')]; print('Voz limpia OK - GPU:', torch.cuda.is_available())"
if errorlevel 1 (
  echo.
  echo Algo fallo. Mandame una captura de esta ventana y lo arreglo.
  pause
  exit /b 1
)
findstr /v /b "voxsep_python=" "%CFG%" > "%CFG%.tmp"
move /y "%CFG%.tmp" "%CFG%" >nul
>>"%CFG%" echo voxsep_python=%PY%
echo.
echo Listo. Cierra Pillo Studio y vuelve a abrirlo.
echo En el menu FX de un canal: "Separar voz limpia (para entrenar)".
pause
exit /b 0
