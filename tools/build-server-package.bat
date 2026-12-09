@echo off
REM Builds ProjectFuse-Server-<version>.zip: a self-contained dedicated server
REM folder (headless host + backend + runtimes + DLLs).
REM
REM   tools\build-server-package.bat
setlocal
cd /d "%~dp0.."

set "OUT=out\server"
if exist "%OUT%" rmdir /s /q "%OUT%"
mkdir "%OUT%"

echo [1/4] wrapper + injector
call installer\build-msi.bat >nul 2>nul
copy /y installer\bin-src\FuseServer.exe "%OUT%\" >nul
if not exist "%OUT%\FuseServer.exe" (
    "%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:exe /platform:anycpu /optimize+ ^
        /win32icon:"installer\brand\fuse.ico" /out:"%OUT%\FuseServer.exe" ^
        /r:System.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll installer\bin-src\InjectorStub.cs || exit /b 1
)
copy /y custom_injector.py "%OUT%\" >nul
copy /y installer\files\server.config.json "%OUT%\config.json" >nul
copy /y installer\files\README-SERVER.txt "%OUT%\" >nul

echo [2/4] runtimes
robocopy runtime "%OUT%\runtime" /E /NFL /NDL /NJH /NJS /NP /XF *.zip >nul

echo [3/4] backend
robocopy backend\lawinserver "%OUT%\backend\lawinserver" /E /NFL /NDL /NJH /NJS /NP /XD .git /XF *.bak >nul

echo [4/4] dlls + zip
mkdir "%OUT%\deps" 2>nul
copy /y launcher\src\assets\dlls\reboot_custom3.dll "%OUT%\deps\" >nul
if exist launcher\src\assets\dlls\cobalt.dll (
    copy /y launcher\src\assets\dlls\cobalt.dll "%OUT%\deps\" >nul
) else (
    powershell -NoProfile -Command "[IO.File]::WriteAllBytes('%OUT%\deps\cobalt.dll',[Convert]::FromBase64String((Get-Content launcher/src/assets/dlls/cobalt.dll.b64 -Raw)))"
)
if not exist dist mkdir dist
powershell -NoProfile -Command "Compress-Archive -Path '%OUT%\*' -DestinationPath 'dist\ProjectFuse-Server-1.0.0.zip' -CompressionLevel Optimal -Force"
echo.
echo Done: dist\ProjectFuse-Server-1.0.0.zip
