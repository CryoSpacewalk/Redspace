@echo off
rem Builds out\<Config>\redspace.dll and self-contained out\<Config>\redspace.exe (32-bit x86) via MSBuild.
rem Usage:
rem   build.bat [Release|Debug] [build|rebuild|clean]
rem Optional env vars:
rem   MSBUILD   path to MSBuild.exe (auto-detected via vswhere/PATH if unset)
setlocal
cd /d "%~dp0"

set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Release"
set "TARGET=%~2"
if "%TARGET%"=="" set "TARGET=Build"

if /i "%CONFIG%"=="clean" (
  set "CONFIG=Release"
  set "TARGET=Clean"
) else if /i "%CONFIG%"=="rebuild" (
  set "CONFIG=Release"
  set "TARGET=Rebuild"
)

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not defined MSBUILD if exist "%VSWHERE%" (
  for /f "usebackq delims=" %%P in (`"%VSWHERE%" -sort -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find MSBuild\**\Bin\MSBuild.exe`) do (
    if not defined MSBUILD set "MSBUILD=%%P"
  )
)
if not defined MSBUILD if exist "%VSWHERE%" (
  for /f "usebackq delims=" %%P in (`"%VSWHERE%" -sort -products * -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe`) do (
    if not defined MSBUILD set "MSBUILD=%%P"
  )
)
if not defined MSBUILD (
  for /f "usebackq delims=" %%P in (`where msbuild.exe 2^>nul`) do (
    if not defined MSBUILD set "MSBUILD=%%P"
  )
)
if not defined MSBUILD (
  for %%D in (
    "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
    "C:\Program Files\Microsoft Visual Studio\2022\BuildTools"
    "C:\Program Files\Microsoft Visual Studio\2022\Community"
    "C:\Program Files\Microsoft Visual Studio\2022\Professional"
    "C:\Program Files\Microsoft Visual Studio\2022\Enterprise"
  ) do (
    if not defined MSBUILD if exist "%%~D\MSBuild\Current\Bin\MSBuild.exe" set "MSBUILD=%%~D\MSBuild\Current\Bin\MSBuild.exe"
  )
)
if not defined MSBUILD (
  echo ERROR: MSBuild not found. Install Visual Studio 2022 / Build Tools with C++ or set MSBUILD.
  exit /b 1
)

"%MSBUILD%" redspace.sln /t:%TARGET% /p:Configuration=%CONFIG% /p:Platform=Win32 /m /nr:false /nologo /v:minimal
if errorlevel 1 exit /b %ERRORLEVEL%

if /i not "%TARGET%"=="Clean" (
  echo Built out\%CONFIG%\redspace.dll
  echo Built out\%CONFIG%\redspace.exe
)
