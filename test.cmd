@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
call build.cmd || goto fail
call "%CIFVSDIR%\activate.cmd" || goto fail
cl /nologo /W3 /WX /O2 /MT /G5 /Iinclude tests\vqt.c build\CIFCore_MT.lib /Fobuild\testvq.obj /Febuild\testvq.exe || goto fail
build\testvq.exe || goto fail
popd
exit /b 0
:fail
popd
exit /b 1
