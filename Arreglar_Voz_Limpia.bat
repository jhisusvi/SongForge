@echo off
chcp 65001 >nul
title Arreglar la voz limpia (usar la GPU)
echo.
echo Al instalar el separador se cambio torch por una version sin GPU (va muy lento).
echo Aqui se vuelve a poner torch para tu tarjeta (CUDA 12.8). Descarga unos 3 GB.
echo.
set "PY=%USERPROFILE%\SongForge\vozlimpia-venv\Scripts\python.exe"
if not exist "%PY%" (
  echo No encuentro el entorno de voz limpia. Ejecuta antes Instalar_Voz_Limpia.bat.
  pause
  exit /b 1
)
"%PY%" -m pip install --force-reinstall --no-deps torch torchvision torchaudio --index-url https://download.pytorch.org/whl/cu128
if errorlevel 1 (
  echo Fallo la instalacion. Mandame una captura de esta ventana.
  pause
  exit /b 1
)
"%PY%" -c "import torch; ok=torch.cuda.is_available(); print('torch', torch.__version__, '- GPU:', ok, torch.cuda.get_device_name(0) if ok else ''); raise SystemExit(0 if ok else 1)"
if errorlevel 1 (
  echo.
  echo Sigue sin ver la GPU. Mandame una captura de esta ventana.
  pause
  exit /b 1
)
echo.
echo Listo: la voz limpia ya usa la GPU. Cierra y vuelve a abrir Pillo Studio.
pause
exit /b 0
