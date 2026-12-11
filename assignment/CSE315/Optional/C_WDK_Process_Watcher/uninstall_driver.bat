@echo off
rem ==========================================================================
rem  uninstall_driver.bat - stops and removes the proc_watch.sys driver
rem  Run it in an ADMINISTRATOR command prompt.
rem ==========================================================================
rem 1. Unload the driver: Windows calls DriverUnload, which removes the callback
sc stop procWatch
rem 2. Remove the service entry from the registry
sc delete procWatch
