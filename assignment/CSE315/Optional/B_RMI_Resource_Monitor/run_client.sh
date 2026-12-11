#!/bin/bash
# usage: ./run_client.sh [server-host] [client-name]
cd "$(dirname "$0")"
java -cp out client.MonitorClient "$@"
