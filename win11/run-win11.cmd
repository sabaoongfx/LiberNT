@echo off
rem Run from an elevated prompt in the checkout: win11\run-win11.cmd
set H=%~dp0
if not exist "%H%results" mkdir "%H%results"
ver > "%H%results\system.txt"
reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" /v DisplayVersion >> "%H%results\system.txt"
reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" /v UBR >> "%H%results\system.txt"
certutil -hashfile "%H%dwmstack_apitest.exe" SHA256 >> "%H%results\system.txt"
"%H%dwmstack_apitest.exe" layered_flush > "%H%results\layered_flush.log" 2>&1
echo exit code %ERRORLEVEL% >> "%H%results\layered_flush.log"
type "%H%results\layered_flush.log"
