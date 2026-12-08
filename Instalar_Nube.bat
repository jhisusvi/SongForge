@echo off
chcp 65001 >nul
title Configurar el entrenamiento de voces en la nube (Modal)
echo.
echo Entrenar voces en la nube con Modal (GPU A100, mas rapido que en tu PC).
echo.
echo Antes de seguir:
echo   1. Crea una cuenta gratis en https://modal.com
echo   2. (Recomendado) Anade una tarjeta en Settings ^> Billing: asi Modal te regala
echo      30 dolares de credito cada mes (sin tarjeta son 5). Una voz cuesta mas o menos
echo      entre 0,5 y 2 dolares de GPU, asi que normalmente sale gratis.
echo.
pause
set "CFG=%USERPROFILE%\SongForge\config.ini"
if not exist "%CFG%" (
  echo No encuentro %CFG%. Ejecuta primero Instalar_Autoarranque.bat.
  pause
  exit /b 1
)
set "PY="
for /f "tokens=1,* delims==" %%A in ('findstr /b "seedvc_python=" "%CFG%"') do set "PY=%%B"
if not defined PY (
  echo Primero instala el cambio de voz con Instalar_Voz.bat.
  pause
  exit /b 1
)
if not exist "%PY%" (
  echo No encuentro el Python de Seed-VC: %PY%
  echo Vuelve a ejecutar Instalar_Voz.bat.
  pause
  exit /b 1
)
echo Usando: %PY%
set "USEUV=0"
where uv >nul 2>nul && set "USEUV=1"
echo.
echo Instalando Modal...
if "%USEUV%"=="1" (
  uv pip install --python "%PY%" modal
) else (
  "%PY%" -m pip install modal
)
"%PY%" -c "import modal; print('Modal', modal.__version__)"
if errorlevel 1 (
  echo Algo fallo. Mandame una captura de esta ventana y lo arreglo.
  pause
  exit /b 1
)
echo.
echo Ahora se abre el navegador para conectar tu cuenta de Modal. Acepta y vuelve aqui.
"%PY%" -m modal token new
if errorlevel 1 (
  echo No se pudo conectar la cuenta. Mandame una captura de esta ventana.
  pause
  exit /b 1
)
echo.
echo Subiendo a tu cuenta de Modal el generador de canciones (ACE-Step en la nube)...
echo La primera vez tarda unos minutos porque prepara el entorno.
"%PY%" -m modal deploy "%~dp0server\cloud_song.py"
if errorlevel 1 (
  echo No se pudo subir el generador de canciones. Mandame una captura de esta ventana.
  echo ^(El entrenamiento de voces en la nube puede funcionar igualmente.^)
  pause
)
findstr /v /b "cloud_ready=" "%CFG%" > "%CFG%.tmp"
move /y "%CFG%.tmp" "%CFG%" >nul
>>"%CFG%" echo cloud_ready=1
echo.
echo Listo. Cierra Pillo Studio y FL Studio un momento (para reiniciar el servidor)
echo y vuelve a abrir Pillo Studio. En Voces ^> "+ Entrenar una voz" elige
echo "Donde entrenar: En la nube", y en "Generar cancion" marca "Generar en la nube".
echo La primera vez tarda unos minutos mas porque Modal prepara el entorno.
pause
exit /b 0
