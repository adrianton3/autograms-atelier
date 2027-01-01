#!/bin/sh
# Usage: genesis/ad-hoc/build.sh
# Needs the same as genesis/build.sh. Creates genesis/build/ad-hoc.bin; to run it in an emulator:
#   blastem genesis/build/ad-hoc.bin
set -e
cd "$(dirname "$0")"
build=../build
mkdir -p $build

node make-presets.js > $build/presets.h

gcc -O2 -Wall -Wextra -DHOST -I$build search.c fast.c letters.c sentence.c host.c -o $build/ad-hoc-host

target=m68k-linux-gnu
# see genesis/build.sh
flags="-m68000 -fno-store-merging -O2 -std=gnu2x -ffreestanding -fno-builtin -fomit-frame-pointer -fno-pic -Wall -Wextra -I$build"

for name in ad-hoc ad-hoc-benchmark; do
    define=$([ $name = ad-hoc-benchmark ] && echo -DBENCHMARK || true)
    $target-gcc $flags $define -nostdlib -no-pie -static -Wl,--build-id=none,-z,noexecstack,--no-warn-rwx-segments -T genesis.ld \
        ../boot.s fast.s search.c letters.c sentence.c keyboard.c ../console.c main.c -o $build/$name.elf
    $target-objcopy -O binary $build/$name.elf $build/$name.bin
done

ls -l $build/ad-hoc*.bin
