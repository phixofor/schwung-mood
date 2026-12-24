#!/bin/sh
# Builds mood.so for Move (aarch64 Linux), tests it, also in Schwung's own signal chain, and packs mood-module.tar.gz.
# Needs `pip install ziglang==0.14.1` and Schwung's sources: ./build.sh path/to/schwung/src/
set -e
cd "$(dirname "$0")"
S=${1:?the path to the src folder of Schwung}
M=build/here/modules
mkdir -p $M/chain $M/audio_fx/mood $M/sound_generators/linein
ZIG="${PYTHON:-python3} -m ziglang"
CC="$ZIG c++ -std=c++17 -O2 -Wall -Wextra -Isrc"
SO="-shared -fPIC -fvisibility=hidden -fno-exceptions -fno-rtti src/mood.cpp"
$CC -target aarch64-linux-gnu.2.17 -s $SO -o mood/mood.so

$CC tests/test.cpp -o build/test
build/test

# the same chain that runs on Move, with this computer's version of the module
$CC $SO -o $M/audio_fx/mood/mood.so
C="$ZIG cc -O2 -w -fno-sanitize=all -shared -fPIC -I$S -I$S/host"
$C "$S"/modules/chain/dsp/*.c "$S"/host/unified_log.c "$S"/host/lane_*.c -lm -ldl -lpthread -o $M/chain/dsp.so
$C "$S"/modules/sound_generators/linein/linein.c -lm -o $M/sound_generators/linein/dsp.so
cp mood/module.json $M/audio_fx/mood/
cp "$S"/modules/chain/module.json $M/chain/
cp "$S"/modules/sound_generators/linein/module.json $M/sound_generators/linein/
$CC tests/chain.cpp -ldl -o build/chain
build/chain "$PWD/build/here" 2500

tar --owner=0 --group=0 -czf mood-module.tar.gz mood
