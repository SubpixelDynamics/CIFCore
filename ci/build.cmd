@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not defined CIFVSDIR exit /b 1
if not defined CIFSDK exit /b 1
python "%CIFVSDIR%\ci\verify.py" || exit /b 1
python "%CIFSDK%\..\ci\verify.py" || exit /b 1
call test.cmd || exit /b 1
call examples\build.cmd || exit /b 1
call "%CIFVSDIR%\activate.cmd" || exit /b 1
for %%R in (MT MD) do (
  cl /nologo /W3 /WX /O2 /%%R /G5 /Iinclude tests\scene.c build\scene_%%R.obj /Fobuild\check_%%R.obj /Febuild\check_%%R.exe || exit /b 1
  build\check_%%R.exe || exit /b 1
)
exit /b 0
