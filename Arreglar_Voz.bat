@echo off
if "%~1"=="run" goto main
start "" cmd /k call "%~f0" run
exit /b
:main
title Arreglar el cambio de voz
set VENV=%USERPROFILE%\SongForge\seedvc-venv
if not exist "%VENV%\Scripts\python.exe" goto nov
copy /y "%~dp0Parche_Voz.py" "%VENV%\Lib\site-packages\sitecustomize.py" >nul
if errorlevel 1 goto fallo
"%VENV%\Scripts\python.exe" -m pip install soundfile >nul 2>&1
"%VENV%\Scripts\python.exe" -m pip uninstall -y hf_xet >nul 2>&1
"%VENV%\Scripts\python.exe" -c "import soundfile; print('soundfile OK')"
echo.
echo Listo. Cierra el servidor y Pillo Studio y vuelvelos a abrir.
pause
exit /b 0
:nov
echo No encuentro el entorno de voz. Ejecuta primero Instalar_Voz.bat.
pause
exit /b 1
:fallo
echo Algo fallo. Mandame una captura.
pause
exit /b 1
