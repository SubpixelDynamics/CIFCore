@echo off
setlocal
rem Run from any folder. Supply absolute paths to a source snapshot and
rem one or more System directories containing converted VQT textures.
if "%~2"=="" goto usage
if not defined CIFVSDIR set "CIFVSDIR=%~dp0..\..\VC6-SP6"
if not exist "%~1\tests\cache.cpp" goto usage
call "%~dp0..\build.cmd" || exit /b 1
call "%CIFVSDIR%\activate.cmd" || exit /b 1
set "OUT=%~dp0..\build"
cl /nologo /O2 /MT /GX /I"%~1" /I"%~1\tests" /I"%~1\Inc" /I"%~dp0..\include" /DCIFDRV_ENGINE=1 "%~dp0cifdrv-parity.cpp" "%OUT%\CIFCore_MT.lib" /Fo"%OUT%\parity.obj" /Fe"%OUT%\parity.exe" || exit /b 1
:next
shift
if "%~1"=="" exit /b 0
"%OUT%\parity.exe" "%~1" || exit /b 1
goto next
:usage
echo Usage: cifdrv-parity.cmd PATH_TO_UNMODIFIED_CIFDRV PATH_TO_VQT_FILES [ADDITIONAL_DIRECTORY ...]
exit /b 2
