@echo off
rem For someone who has never built a program: double-click this. It builds Unbridled Chaos
rem and starts it. If something goes wrong the window stays open, so that what went wrong
rem can be read. (BUILDING.md has the steps that come before this one.)
rem Anything written after the file's name is handed to the program when it starts.
setlocal
title Unbridled Chaos: building
if not exist "%~dp0build.ps1" goto notunzipped
echo.
echo Building Unbridled Chaos. The first time takes a few minutes, and the window fills
echo with text while it works. That is normal.
echo.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" -AppOnly
if not "%errorlevel%"=="0" goto failed
if not exist "%~dp0build\Release\UnbridledChaos.exe" goto failed
echo.
echo Built. Starting Unbridled Chaos...
start "" "%~dp0build\Release\UnbridledChaos.exe" %*
exit /b 0

:notunzipped
echo ------------------------------------------------------------------------------
echo  The rest of the project is not beside this file.
echo.
echo  If you opened it from inside a zip: close this window, right-click the zip,
echo  choose "Extract All", and double-click "Build and run.cmd" in the folder that
echo  makes.
echo ------------------------------------------------------------------------------
echo.
pause
exit /b 1

:failed
echo.
echo ------------------------------------------------------------------------------
echo  The build did not finish. The lines above this box say why.
echo.
echo  If they say "vswhere.exe not found" or "No Visual Studio ... was found":
echo    Microsoft's build tools are not installed yet, or "Desktop development
echo    with C++" was not ticked when they were. BUILDING.md, step 2, has the way.
echo.
echo  If they say "CMake not found":
echo    run that installer again, choose Modify, and tick "C++ CMake tools for
echo    Windows" in the list on the right.
echo.
echo  If they say "running scripts is disabled on this system":
echo    whoever looks after this PC has forbidden it, and only they can allow it.
echo.
echo  Anything else: select the text in this window with the mouse, press Enter to
echo  copy it, and send it with a report (BUILDING.md says where).
echo ------------------------------------------------------------------------------
echo.
pause
exit /b 1
