@echo off
REM Assembles a release folder, builds the MSI, zips the portable build and
REM writes checksums.
REM
REM   tools\build-release.bat
REM
REM Requires, once:
REM   cd launcher && npm install
REM   runtime\node.exe                      (Node 22 x64)
REM   runtime\python\                       (CPython 3.12 embeddable, amd64)
REM   tools\wix\tools\candle.exe            (WiX 3.14)
setlocal enabledelayedexpansion
cd /d "%~dp0.."

set "OUT=%CD%\out\release"

if not exist "launcher\node_modules\electron\dist\electron.exe" (
    echo launcher\node_modules is missing - run: cd launcher ^&^& npm install
    exit /b 1
)
if not exist "backend\lawinserver\node_modules\express\package.json" (
    echo backend\lawinserver\node_modules is missing - run: cd backend\lawinserver ^&^& npm install
    exit /b 1
)

echo [1/4] assembling %OUT%
if exist out\release rmdir /s /q out\release
mkdir out\release

robocopy launcher out\release\launcher /E /NFL /NDL /NJH /NJS /NP /XD logs /XF capture.png release_check.png >nul
robocopy backend\lawinserver out\release\backend\lawinserver /E /NFL /NDL /NJH /NJS /NP /XD .git /XF *.bak >nul
robocopy runtime out\release\runtime /E /NFL /NDL /NJH /NJS /NP /XF *.zip >nul
copy /y custom_injector.py out\release\custom_injector.py >nul
copy /y installer\files\README.txt out\release\README.txt >nul
copy /y docs\DISCORD.md out\release\DISCORD-SETUP.txt >nul

copy /y installer\bin-src\FuseServer.exe out\release\FuseServer.exe >nul 2>nul
copy /y installer\bin-src\FuseClient.exe out\release\FuseClient.exe >nul 2>nul

copy /y installer\bin-src\ProjectFuse.exe out\release\ProjectFuse.exe >nul 2>nul
if not exist out\release\ProjectFuse.exe (
    "%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /platform:anycpu /optimize+ ^
        /win32icon:"installer\brand\fuse.ico" /out:"out\release\ProjectFuse.exe" ^
        /r:System.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll installer\bin-src\ProjectFuseStub.cs || exit /b 1
)

> "out\release\Start Project Fuse.bat" echo @echo off
>> "out\release\Start Project Fuse.bat" echo cd /d "%%~dp0"
>> "out\release\Start Project Fuse.bat" echo start "" "%%~dp0ProjectFuse.exe"

echo [2/4] MSI
call installer\build-msi.bat "%OUT%"
if errorlevel 1 exit /b 1

echo [3/4] portable zip
if not exist dist mkdir dist
powershell -NoProfile -Command "Compress-Archive -Path '%OUT%\*' -DestinationPath 'dist\ProjectFuse-Portable-1.0.0.zip' -CompressionLevel Optimal -Force"
if errorlevel 1 exit /b 1

echo [4/4] checksums
powershell -NoProfile -Command "Get-ChildItem dist\ProjectFuse-* | Get-FileHash -Algorithm SHA256 | ForEach-Object { \"{0}  {1}\" -f $_.Hash.ToLower(), (Split-Path $_.Path -Leaf) } | Set-Content dist\SHA256SUMS.txt -Encoding ASCII"

echo.
dir /b dist
echo.
echo Done. Upload everything in dist\ to the release.
