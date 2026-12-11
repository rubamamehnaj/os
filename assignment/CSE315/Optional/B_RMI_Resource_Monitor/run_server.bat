@echo off
rem On a LAN, pass this machine's IP:  run_server.bat 192.168.1.23
cd /d "%~dp0"
if "%~1"=="" (java -cp out server.MonitorServer) else (java -Djava.rmi.server.hostname=%1 -cp out server.MonitorServer)
