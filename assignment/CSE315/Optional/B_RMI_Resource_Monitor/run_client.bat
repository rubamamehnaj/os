@echo off
rem usage: run_client.bat [server-host] [client-name]
cd /d "%~dp0"
java -cp out client.MonitorClient %*
