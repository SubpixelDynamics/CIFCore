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
call :driver default || exit /b 1
call :driver glide /DCIF_MOCK_GLIDE || exit /b 1
exit /b 0

:driver
if not exist build\%1 mkdir build\%1
pushd build\%1 || exit /b 1
set "FLAGS=/nologo /W3 /WX /O2 /MT /G5 %2 /I..\..\include"
cl %FLAGS% /I"%CIFSDK%" /LD ..\..\tests\mock.c user32.lib /Femockdrivers.dll /link /def:..\..\tests\mock.def || goto failed
cl %FLAGS% /I"%CIFSDK%" /DCIF_TEST_DRIVERS ..\..\tests\driver.c ..\..\src\device.c user32.lib version.lib /Fedriver.exe || goto failed
driver.exe || goto failed
popd
exit /b 0
:failed
popd
exit /b 1
