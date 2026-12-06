@echo off
chcp 65001 >nul
title Instalar arranque automatico de SongForge
echo.
echo Configurando SongForge...
echo.
set "ACE=%USERPROFILE%\Downloads\ACE-Step\ACE-Step-1.5"
if not exist "%ACE%\start_api_server.bat" (
  echo No encuentro ACE-Step en:
  echo   %ACE%
  echo.
  set /p ACE=Escribe la ruta de la carpeta ACE-Step-1.5 y pulsa Enter: 
)
if not exist "%ACE%\start_api_server.bat" (
  echo.
  echo No se encontro start_api_server.bat en esa carpeta. Nada configurado.
  pause
  exit /b 1
)
if not exist "%USERPROFILE%\SongForge" mkdir "%USERPROFILE%\SongForge"
(
  echo server_dir=%~dp0
  echo acestep_dir=%ACE%
) > "%USERPROFILE%\SongForge\config.ini"
echo Listo. Configuracion guardada en:
echo   %USERPROFILE%\SongForge\config.ini
echo.
echo Ahora, al abrir el plugin SongForge en FL Studio, se encienden solos
echo el servidor y ACE-Step. Ya no tienes que abrir ventanas negras.
echo.
pause
