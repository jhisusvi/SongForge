@echo off
if "%~1"=="run" goto main
start "" cmd /k call "%~f0" run
exit /b
:main
chcp 65001 >nul
title Instalar el cambio de voz - Seed-VC
echo.
echo Instalando el cambio de voz. Se instala aparte para no tocar ACE-Step.
echo Descarga varios GB la primera vez, asi que puede tardar un buen rato.
echo.
set "BASE=%USERPROFILE%\SongForge"
set "CFG=%BASE%\config.ini"
set "VENV=%BASE%\seedvc-venv"
set "REPO=%BASE%\seed-vc"
set "VPY=%VENV%\Scripts\python.exe"
if not exist "%CFG%" goto nocfg

echo [1/4] Descargando Seed-VC...
if exist "%REPO%\inference.py" goto haverepo
where git >nul 2>nul
if not errorlevel 1 git clone --depth 1 https://github.com/Plachtaa/seed-vc "%REPO%"
if exist "%REPO%\inference.py" goto haverepo
powershell -NoProfile -Command "Invoke-WebRequest https://github.com/Plachtaa/seed-vc/archive/refs/heads/main.zip -OutFile '%BASE%\seedvc.zip'; Expand-Archive -Force '%BASE%\seedvc.zip' '%BASE%\seedvc_tmp'; Move-Item -Force (Get-ChildItem '%BASE%\seedvc_tmp')[0].FullName '%REPO%'"
if not exist "%REPO%\inference.py" goto fallo
:haverepo

echo [2/4] Creando el entorno de Python...
set "USEUV=0"
where uv >nul 2>nul && set "USEUV=1"
if not exist "%VPY%" goto novenv
"%VPY%" -c "pass" >nul 2>nul
if not errorlevel 1 goto havevenv
echo El entorno de voz anterior esta roto (su Python ya no existe). Lo creo de nuevo...
rmdir /s /q "%VENV%"
:novenv
if exist "%VPY%" goto havevenv
if "%USEUV%"=="1" goto venvuv
set "ACE="
for /f "tokens=1,* delims==" %%A in ('findstr /b "acestep_dir=" "%CFG%"') do set "ACE=%%B"
set "ACEPY=%ACE%\.venv\Scripts\python.exe"
if not exist "%ACEPY%" goto nopython
"%ACEPY%" -m venv "%VENV%"
goto venvdone
:venvuv
uv python install 3.11
uv venv "%VENV%" --python 3.11
:venvdone
if not exist "%VPY%" goto fallo
:havevenv

echo [3/4] Instalando PyTorch con soporte para tu tarjeta RTX 50...
call :pipi torch torchvision torchaudio --index-url https://download.pytorch.org/whl/cu128
if errorlevel 1 goto fallo
echo Instalando el resto de piezas...
findstr /v /b /i /c:"--" /c:"torch" /c:"resemblyzer" /c:"webrtcvad" /c:"#" "%REPO%\requirements.txt" > "%VENV%\req_filtrado.txt"
>"%VENV%\ov.txt" echo webrtcvad ; sys_platform == 'never'
if "%USEUV%"=="1" goto reqUV
call :pipi -r "%VENV%\req_filtrado.txt"
goto reqOK
:reqUV
call :pipi -r "%VENV%\req_filtrado.txt" --override "%VENV%\ov.txt"
:reqOK
if errorlevel 1 goto fallo
rem Opcional: no hace falta compilador, si falla se ignora
call :pipi webrtcvad-wheels
call :pipi resemblyzer --no-deps

copy /y "%~dp0Parche_Voz.py" "%VENV%\Lib\site-packages\sitecustomize.py" >nul
"%VPY%" -m pip install soundfile >nul 2>&1
echo [4/4] Comprobando...
"%VPY%" -c "import torch; print('torch', torch.__version__, '- GPU:', torch.cuda.is_available())"
if errorlevel 1 goto fallo

findstr /v /b /c:"seedvc_python=" /c:"seedvc_dir=" "%CFG%" > "%CFG%.tmp"
move /y "%CFG%.tmp" "%CFG%" >nul
>>"%CFG%" echo seedvc_python=%VPY%
>>"%CFG%" echo seedvc_dir=%REPO%
echo.
echo Listo. Cierra Pillo Studio y vuelvelo a abrir.
echo En un canal con voz: boton FX y "Cambiar la voz de este canal".
echo La primera conversion descarga los modelos de voz y tarda mas.
pause
exit /b 0

:pipi
if "%USEUV%"=="1" goto pipiuv
"%VPY%" -m pip install %*
exit /b %errorlevel%
:pipiuv
uv pip install --python "%VPY%" %*
exit /b %errorlevel%

:nocfg
echo No encuentro %CFG%. Ejecuta primero Instalar_Autoarranque.bat.
pause
exit /b 1

:nopython
echo No encuentro el Python de ACE-Step ni uv. Mandame una captura de esta ventana.
pause
exit /b 1

:fallo
echo.
echo Algo fallo. Mandame una captura de esta ventana y lo arreglo.
pause
exit /b 1
