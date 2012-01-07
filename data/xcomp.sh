#!/bin/sh
set -eu

export CC=/home/cunha/work/tch/CSDK/BIN_SDK/cant-8_0.0.0.0.0_binsdk/tools/gcc-3.4.6/bin/mips-linux-gcc
export CXX=/home/cunha/work/tch/CSDK/BIN_SDK/cant-8_0.0.0.0.0_binsdk/tools/gcc-3.4.6/bin/mips-linux-g++
export CFLAGS="-I/home/cunha/work/tch/src/xcomp/libs/include/"
export CXXFLAGS="-I/home/cunha/work/tch/src/xcomp/libs/include/"
export LDFLAGS="-L/home/cunha/work/tch/CSDK/BIN_SDK/cant-8_0.0.0.0.0_binsdk/tools/gcc-3.4.6/lib
-lrt -L/home/cunha/work/tch/src/xcomp/libs/lib/ -lpcap -lnet"
./configure --host mips32-linux
make clean
make
