#!/bin/bash

#---------------------------------------------------------------------------------------------------
# Create the lib folder.
#---------------------------------------------------------------------------------------------------
if [ ! -d lib ]; then
    mkdir lib
fi

cd lib

#---------------------------------------------------------------------------------------------------
# Clone dependencies.
#---------------------------------------------------------------------------------------------------
if [ ! -d json ]; then
    git clone --depth=1 https://github.com/nlohmann/json.git json
fi

if [ ! -d argparse ]; then
    git clone --depth=1 https://github.com/p-ranav/argparse.git argparse
fi

cd ..

#---------------------------------------------------------------------------------------------------
# Build the cpp-jsonize program.
#---------------------------------------------------------------------------------------------------
if [ ! -d "/usr/lib/llvm-14/lib" ]; then
    echo "cpp-jsonize requires llvm-14 to compile."
    exit 1
fi

if [ "$1" == "--debug" ]; then
    clang++ -std=c++17 jsonize.cpp -o cpp-jsonize -g -O0 -fstandalone-debug -I/usr/lib/llvm-14/include -L/usr/lib/llvm-14/lib -I./lib/argparse/include -lclang
    echo "Built in debug mode"
else
    clang++ -std=c++17 jsonize.cpp -o cpp-jsonize -O -I/usr/lib/llvm-14/include -L/usr/lib/llvm-14/lib -I./lib/argparse/include -lclang
fi
