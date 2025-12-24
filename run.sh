#!/usr/bin/env bash
set -x
BF=${1:-bf.bf}
OUT=hello

./bfcc "$BF" > out.s
nasm -felf64 out.s -o out.o
gcc out.o -o "$OUT"
./"$OUT"


