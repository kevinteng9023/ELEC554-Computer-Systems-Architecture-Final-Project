#!/bin/sh
# Validate emitted text separately from instruction records.
set -eu
compiler=./build/gimc
for mode in retention reload; do
    "$compiler" emit "$mode" < examples/demo.gim > "results/demo_$mode.asm"
    cmp "examples/${mode}_2.golden" "results/demo_$mode.asm"
done

reject() {
    if "$compiler" "$@" > build/rejected.out 2> build/rejected.err; then
        echo "FAIL: accepted invalid command: $*" >&2
        exit 1
    fi
    test ! -s build/rejected.out
    grep -q '^ERROR:' build/rejected.err
}

reject emit bad_schedule 'matvec W X Y 1'
reject emit retention 'matvec W X X 2'
reject emit reload 'matvec W X Y 9'
reject compare examples/demo.txt 'matvec W X Y 1'
reject compare examples/demo.txt 'matvec W X Y 3'
echo "PASS: both hand-written K=2 listings and 5 CLI rejection cases"
