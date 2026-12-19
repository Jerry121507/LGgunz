@echo off
setlocal
chcp 65001 >nul
pushd "%~dp0" || exit /b 1
if not exist "Windows\runtime\python.exe" goto incomplete
if not exist "Windows\server.py" goto incomplete
if not exist "Town.data" goto incomplete
if not exist "MacApp\settings.js" goto incomplete
if not exist "whiplash-gunz\build-release\hash_manifest.json" goto incomplete
"Windows\runtime\python.exe" -I -B -X utf8 "Windows\server.py"
if errorlevel 1 pause
popd
exit /b
:incomplete
echo Missing game files. Extract the entire Gunz folder before launching.
pause
popd
exit /b 1
