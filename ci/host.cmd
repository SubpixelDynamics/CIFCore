@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
pushd "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer" || exit /b 1
for /f "usebackq tokens=*" %%V in (`vswhere.exe -latest -version "[17.0,18.0)" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
popd
call "%VSROOT%\VC\Auxiliary\Build\vcvarsall.bat" x86 || exit /b 1
if not exist build mkdir build
pushd build || exit /b 1
cl /nologo /W3 /WX /O2 /I..\include /c ..\src\vqt.c /Foreader.obj || exit /b 1
cl /nologo /W3 /WX /O2 /I..\include reader.obj ..\tests\vqt.c /Fehost_vqt.exe || exit /b 1
host_vqt.exe || exit /b 1
cl /nologo /W3 /WX /O2 /I..\include /c ..\examples\scene.c /Fodemo.obj || exit /b 1
cl /nologo /W3 /WX /O2 /I..\include demo.obj ..\tests\scene.c /Fehost_scene.exe || exit /b 1
host_scene.exe || exit /b 1
popd
