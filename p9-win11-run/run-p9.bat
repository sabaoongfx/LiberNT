@echo off
cd /d "%~dp0"
echo Running the P9 checks, 3 rounds. Do not touch the mouse or keyboard until "Finished" appears.
if not exist results mkdir results
ver > results\winver.txt
for %%R in (1 2 3) do (
    p9_apitest.exe FrameChangeUpdateRegion > results\frame_%%R.txt 2>&1
    p9_apitest.exe LayeredNoAttributes     > results\layer_%%R.txt 2>&1
    p9_apitest.exe NoActivateWindowPos     > results\noact_%%R.txt 2>&1
)
findstr /c:"tests executed" results\*.txt
echo Finished. The results are in the results folder.
pause
