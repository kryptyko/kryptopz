@echo off
REM Kryptopz - Archive DLL builds to Build\Release\archive\
setlocal

set "OUT_DIR=%~1"
set "DLL_NAME=%~2"
set "VERSION=%~3"

if "%OUT_DIR%"=="" goto :usage
if "%DLL_NAME%"=="" goto :usage
if "%VERSION%"=="" goto :usage

if not exist "%OUT_DIR%archive" mkdir "%OUT_DIR%archive"

for /f %%i in ('powershell -NoProfile -Command "Get-Date -Format yyyyMMdd_HHmmss"') do set "TIMESTAMP=%%i"

if exist "%OUT_DIR%%DLL_NAME%" (
    copy /Y "%OUT_DIR%%DLL_NAME%" "%OUT_DIR%archive\%DLL_NAME%_v%VERSION%_%TIMESTAMP%.dll" >nul
    echo [Kryptopz] Archived: %DLL_NAME%_v%VERSION%_%TIMESTAMP%.dll
)

goto :eof

:usage
echo Usage: archive_dll.bat ^<out_dir^> ^<dll_name^> ^<version^>
exit /b 1