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
    make debug
    OUTPUT=cpp-jsonize-debug
else
    make release
    OUTPUT=cpp-jsonize-release
fi

if [ "$?" != "0" ]; then
    echo "Fail to compile cpp-jsonize."
    exit 1
fi

#---------------------------------------------------------------------------------------------------
# Run test.
#---------------------------------------------------------------------------------------------------
# Generate the toJSON files.
"./$OUTPUT" -f DSAMPLE_EXTERNAL_DEFINE=10 -p tests/SampleHeader.hpp -b -o tests/toJSON

# Compile the test program.
clang++ -std=c++17 tests/SampleProgram.cpp tests/toJSON.gen.cpp base64.cpp -I. -I/tests -I./lib/json/single_include -DSAMPLE_EXTERNAL_DEFINE=10 -lstdc++ -o tests/SampleProgram

# Try to run it.
./tests/SampleProgram

if [ "$?" != "0" ]; then
    echo "Fail to run tests."
fi