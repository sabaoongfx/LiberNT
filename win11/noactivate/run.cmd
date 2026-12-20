@echo off
cd /d "%~dp0"
ver > result.txt
reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" /v UBR >> result.txt
echo. >> result.txt
echo ==== user32_apitest NoActivateWindowPos >> result.txt
user32_apitest.exe NoActivateWindowPos >> result.txt 2>&1
echo exit code %errorlevel% >> result.txt
type result.txt
pause
