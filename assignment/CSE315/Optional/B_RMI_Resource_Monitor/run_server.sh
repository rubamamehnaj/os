#!/bin/bash
# On a LAN, pass this machine's IP:  ./run_server.sh 192.168.1.23
cd "$(dirname "$0")"
if [ -n "$1" ]; then
    java -Djava.rmi.server.hostname="$1" -cp out server.MonitorServer
else
    java -cp out server.MonitorServer
fi
