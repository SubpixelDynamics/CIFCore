@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
call build.cmd || goto fail
call "%CIFVSDIR%\activate.cmd" || goto fail
for %%R in (MT MD) do (
  cl /nologo /W3 /WX /O2 /%%R /G5 /Iinclude tests\vqt.c build\CIFCore_%%R.lib /Fobuild\testvq_%%R.obj /Febuild\testvq_%%R.exe || goto fail
  build\testvq_%%R.exe || goto fail
)
popd
exit /b 0
:fail
popd
exit /b 1
