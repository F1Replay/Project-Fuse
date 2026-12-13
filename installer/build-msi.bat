@echo off
REM Builds the single-file MSI from a release folder.
REM
REM   build-msi.bat [release-folder]
REM
REM release-folder holds launcher\ and backend\ to package.
REM Default: ..\out\release
setlocal enabledelayedexpansion
cd /d "%~dp0"

set "RELEASE=%~1"
if "%RELEASE%"=="" set "RELEASE=%~dp0..\out\release"

REM WiX 3.14 tools: repo tools\wix\tools, or next to this script
set "WIX=%~dp0..\tools\wix\tools"
if not exist "%WIX%\candle.exe" set "WIX=%~dp0wix"

if not exist "%RELEASE%\launcher\package.json" (
    echo Release folder not found: %RELEASE%
    echo Build one first: tools\build-release.bat
    exit /b 1
)
if not exist "%WIX%\candle.exe" (
    echo WiX tools missing. Unpack WiX 3.14 into tools\wix\tools
    exit /b 1
)
if not exist "%~dp0..\runtime\node.exe" (
    echo runtime\node.exe missing - put Node.js x64 node.exe in runtime\
    exit /b 1
)
if not exist "%~dp0..\runtime\python\python.exe" (
    echo runtime\python missing - unzip the CPython 3.12 embeddable build there
    exit /b 1
)

echo [1/6] helper executables
if not exist bin-src\ProjectFuse.exe (
    "%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /platform:anycpu /optimize+ ^
        /win32icon:"%~dp0brand\fuse.ico" /out:"bin-src\ProjectFuse.exe" ^
        /r:System.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll bin-src\ProjectFuseStub.cs || exit /b 1
)
if not exist bin-src\hosts-helper.exe (
    "%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:exe /platform:anycpu /optimize+ ^
        /out:"bin-src\hosts-helper.exe" /r:System.dll bin-src\HostsHelper.cs || exit /b 1
)

echo [2/6] payload: launcher + backend
if exist msi\payload rmdir /s /q msi\payload
robocopy "%RELEASE%\launcher" "msi\payload\launcher" /E /NFL /NDL /NJH /NJS /NP /XD logs /XF capture.png release_check.png >nul
robocopy "%RELEASE%\backend\lawinserver" "msi\payload\backend\lawinserver" /E /NFL /NDL /NJH /NJS /NP /XD .git /XF *.bak >nul
copy /y "%RELEASE%\custom_injector.py" "msi\payload\custom_injector.py" >nul
if exist files\README.txt copy /y files\README.txt "msi\payload\README.txt" >nul

echo [3/6] payload: bundled runtimes + stubs
robocopy "%~dp0..\runtime" "msi\payload\runtime" /E /NFL /NDL /NJH /NJS /NP /XF *.zip >nul
copy /y bin-src\ProjectFuse.exe "msi\payload\ProjectFuse.exe" >nul
if not exist msi\bin mkdir msi\bin
copy /y bin-src\hosts-helper.exe "msi\bin\hosts-helper.exe" >nul

REM one-click wrappers: server mode / client mode
if exist bin-src\FuseServer.exe copy /y bin-src\FuseServer.exe "msi\payload\FuseServer.exe" >nul
if exist bin-src\FuseClient.exe copy /y bin-src\FuseClient.exe "msi\payload\FuseClient.exe" >nul

if not exist "msi\payload\launcher\src\assets\dlls\cobalt.dll" (
    if not exist "msi\payload\launcher\src\assets\dlls\cobalt.dll.b64" (
        echo Bypass dll missing: expected cobalt.dll or cobalt.dll.b64 in the launcher assets.
        exit /b 1
    )
    echo note: shipping cobalt.dll.b64 - the launcher decodes it into the build folder
)

echo [4/6] harvest
"%WIX%\heat.exe" dir msi\payload -cg PayloadFiles -dr INSTALLFOLDER -gg -sfrag -sreg -scom -srd -var var.PayloadDir -out msi\payload-files.wxs
if errorlevel 1 exit /b 1

echo [5/6] compile
"%WIX%\candle.exe" -nologo -arch x64 -dPayloadDir="%CD%\msi\payload" -dBrandDir="%CD%\brand" ^
    -out msi\ ProjectFuse.wxs msi\payload-files.wxs
if errorlevel 1 exit /b 1

echo [6/6] link
"%WIX%\light.exe" -nologo -ext WixUIExtension -ext WixUtilExtension -cultures:en-us ^
    -sice:ICE38 -sice:ICE43 -sice:ICE57 -sice:ICE61 ^
    -out msi\ProjectFuse-1.0.0.msi msi\ProjectFuse.wixobj msi\payload-files.wixobj
if errorlevel 1 exit /b 1

if not exist "%~dp0..\dist" mkdir "%~dp0..\dist"
copy /y msi\ProjectFuse-1.0.0.msi "%~dp0..\dist\ProjectFuse-Setup-1.0.0.msi" >nul
echo.
echo Done: dist\ProjectFuse-Setup-1.0.0.msi
