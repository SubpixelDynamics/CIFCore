@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
if not defined CIFSDK set "CIFSDK=%CD%\..\Original\3d_rage_pro_sdk_4.1\ragesdk\include"
call "%CIFVSDIR%\activate.cmd" || goto fail
if not exist build mkdir build
cl /nologo /W3 /WX /O2 /MT /G5 /DWIN32 /DNDEBUG /Iinclude /I"%CIFSDK%" /c src\device.c /Fobuild\device.obj || goto fail
cl /nologo /W3 /WX /O2 /MT /G5 /DWIN32 /DNDEBUG /Iinclude /c src\vqt.c /Fobuild\vqt.obj || goto fail
lib /nologo /out:build\CIFCore_MT.lib build\device.obj build\vqt.obj || goto fail
popd
exit /b 0
:fail
popd
exit /b 1
