@echo off
rem ==========================================================================
rem  install_driver.bat - registers and starts the proc_watch.sys driver
rem  Run it in an ADMINISTRATOR command prompt, after booting Windows with
rem  "Disable driver signature enforcement" (Startup Settings, key F7).
rem  Usage: install_driver.bat C:\drivers\proc_watch.sys
rem ==========================================================================
if "%~1"=="" (
    echo Usage: install_driver.bat C:\full\path\to\proc_watch.sys
    exit /b 1
)
rem 1. Register the driver as a kernel service called procWatch
sc create procWatch binPath= "%~1" type= kernel
rem 2. Load it: Windows calls DriverEntry, which registers the process callback
sc start procWatch
echo.
echo Now open and close Notepad or Calculator, and watch the lines in DebugView.
echo When you are done, run uninstall_driver.bat
