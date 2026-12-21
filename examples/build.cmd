@echo off
setlocal
pushd "%~dp0.." || exit /b 1
if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
call "%CIFVSDIR%\activate.cmd" || goto fail
for %%R in (MT MD) do (
  cl /nologo /W3 /WX /O2 /%%R /G5 /Iinclude /c examples\scene.c /Fobuild\scene_%%R.obj || goto fail
  cl /nologo /W3 /WX /O2 /%%R /G5 /Iinclude examples\window.c build\scene_%%R.obj build\CIFCore_%%R.lib kernel32.lib user32.lib version.lib /Fobuild\window_%%R.obj /Febuild\renderer_%%R.exe || goto fail
)
popd
exit /b 0
:fail
popd
exit /b 1
