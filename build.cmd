@echo off
rem Double-click or run from cmd: builds UnbridledChaos.exe (passes any arguments on to build.ps1).
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*
