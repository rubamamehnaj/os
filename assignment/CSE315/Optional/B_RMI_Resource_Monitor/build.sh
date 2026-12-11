#!/bin/bash
# Compile all classes into the folder "out"
cd "$(dirname "$0")"
mkdir -p out
javac -d out src/common/*.java src/server/*.java src/client/*.java && echo "Built into ./out"
