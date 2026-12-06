@echo off
rem Lo lanza el plugin SongForge sin ventana. No hace falta abrirlo a mano.
cd /d "%~dp0server"
set "LOG=%USERPROFILE%\SongForge\server.log"
set "SONGFORGE_BACKEND=acestep"
set "SONGFORGE_LANG=es"
if exist ".venv\Scripts\python.exe" (
  ".venv\Scripts\python.exe" server.py >> "%LOG%" 2>&1
) else if exist "..\.venv\Scripts\python.exe" (
  "..\.venv\Scripts\python.exe" server.py >> "%LOG%" 2>&1
) else (
  python server.py >> "%LOG%" 2>&1
  if errorlevel 1 py -3.12 server.py >> "%LOG%" 2>&1
)
