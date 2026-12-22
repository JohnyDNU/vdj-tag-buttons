@echo off
rem Downloads the VirtualDJ 8 SDK headers into sdk\ (runs fetch-sdk.ps1).
rem   fetch-sdk.cmd -Force   download again
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0fetch-sdk.ps1" %*
exit /b %ERRORLEVEL%
