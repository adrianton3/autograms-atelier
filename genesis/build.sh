#!/bin/sh
# Usage: genesis/build.sh
# Needs node, gcc-m68k-linux-gnu and gcc. Creates genesis/build/autograms.bin; to run it in an emulator:
#   blastem genesis/build/autograms.bin
set -e
cd "$(dirname "$0")"
mkdir -p build

node make-tables.js build

gcc -O2 -Wall -Wextra -DHOST -Ibuild -I. sentence.c host.c -o build/host

target=m68k-linux-gnu
# No -lgcc: some of the routines in there need a newer processor. So numbers with 32 bits can't be multiplied or divided.
# With store merging gcc 13 writes words to odd addresses, which crashes a 68000
flags="-m68000 -fno-store-merging -Os -std=gnu2x -ffreestanding -fno-builtin -fomit-frame-pointer -fno-pic -Wall -Wextra -Ibuild -I."

for name in autograms benchmark; do
    define=$([ $name = benchmark ] && echo -DBENCHMARK || true)
    $target-gcc $flags $define -nostdlib -no-pie -static -Wl,--build-id=none,-z,noexecstack,--no-warn-rwx-segments -Wa,-Ibuild -T genesis.ld \
        boot.s search.s sentence.c console.c main.c -o build/$name.elf
    $target-objcopy -O binary build/$name.elf build/$name.bin
done

ls -l build/*.bin
