@echo off
chcp 65001 >nul
title Instalar el cerebro de Jhivi
echo.
echo Jhivi usara Ollama para entender frases libres.
echo.
set "OLL="
where ollama >nul 2>nul && set "OLL=ollama"
if not defined OLL if exist "%LOCALAPPDATA%\Programs\Ollama\ollama.exe" set "OLL=%LOCALAPPDATA%\Programs\Ollama\ollama.exe"
if not defined OLL goto noollama

set "MODEL=qwen2.5:3b"
echo Descargando el modelo %MODEL% - unos 2 GB, solo la primera vez...
"%OLL%" pull %MODEL%
if errorlevel 1 goto fallo

set "CFG=%USERPROFILE%\SongForge\config.ini"
if not exist "%USERPROFILE%\SongForge" mkdir "%USERPROFILE%\SongForge"
if exist "%CFG%" findstr /v /b "llm_model=" "%CFG%" > "%CFG%.tmp"
if exist "%CFG%.tmp" move /y "%CFG%.tmp" "%CFG%" >nul
>>"%CFG%" echo llm_model=%MODEL%
echo.
echo Listo. Abre Pillo Studio y escribele a Jhivi con tus palabras.
pause
exit /b 0

:noollama
echo No encuentro Ollama. Instalalo desde https://ollama.com/download/windows
echo y vuelve a ejecutar este archivo. Si ya lo instalaste, reinicia sesion de Windows.
start "" https://ollama.com/download/windows
pause
exit /b 1

:fallo
echo No se pudo descargar el modelo. Revisa tu internet y mandame una captura.
pause
exit /b 1
