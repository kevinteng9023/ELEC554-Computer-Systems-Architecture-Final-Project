#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
for tool in clang ld.lld readelf; do
    if ! command -v "$tool" >/dev/null; then
        printf 'Missing %s. On Ubuntu, run sudo apt install clang lld binutils\n' "$tool" >&2
        exit 1
    fi
done
mkdir -p build
for name in add array_sum; do
    clang -x assembler --target=riscv32-unknown-elf -march=rv32i -mabi=ilp32 \
        -nostdlib -fuse-ld=lld -Wl,--no-relax,-e,_start \
        -Wl,-Ttext=0x80000000,-Tdata=0x80001000 \
        "tests/$name.S" -o "build/$name.elf"
    LC_ALL=C readelf -h -l -s "build/$name.elf" > "build/$name.readelf.txt"
    grep -Eq 'Class:[[:space:]]+ELF32' "build/$name.readelf.txt"
    grep -Eq 'Machine:[[:space:]]+RISC-V' "build/$name.readelf.txt"
    grep -Eq 'Entry point address:[[:space:]]+0x80000000' "build/$name.readelf.txt"
    printf 'Built %s.elf at PC 0x80000000\n' "$name"
done
grep -Eq '[[:space:]]80001010[[:space:]].*[[:space:]]result$' build/array_sum.readelf.txt
printf 'Checked the array result address at 0x80001010.\n'
