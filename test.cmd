@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
if not defined CIFSDK set "CIFSDK=%CD%\..\Original\3d_rage_pro_sdk_4.1\ragesdk\include"
call build.cmd || goto fail
call "%CIFVSDIR%\activate.cmd" || goto fail
for %%R in (MT MD) do (
  cl /nologo /W3 /WX /O2 /%%R /G5 /Iinclude tests\vqt.c build\CIFCore_%%R.lib /Fobuild\testvq_%%R.obj /Febuild\testvq_%%R.exe || goto fail
  build\testvq_%%R.exe || goto fail
  cl /nologo /W3 /WX /O2 /%%R /G5 /Iinclude /I"%CIFSDK%" tests\depth.c user32.lib version.lib /Fobuild\depth_%%R.obj /Febuild\depth_%%R.exe /link /OPT:NOREF || goto fail
  build\depth_%%R.exe || goto fail
)
popd
exit /b 0
:fail
popd
exit /b 1
