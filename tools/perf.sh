#!/usr/bin/env bash
# Counts the instructions a picture takes, in Espressif's QEMU. ./susuki perf NAME calls this.
set -euo pipefail
cd "$(dirname "$0")/.."
name="$1"; root="$PWD"; tail=""; [[ "${SU_LANG:-zh}" != en ]] || tail="-en"
work="$root/build/$name$tail/perf"
qemu="$(command -v qemu-system-riscv32 || ls -d "$HOME"/.espressif/tools/qemu-riscv32/*/qemu/bin/qemu-system-riscv32 2>/dev/null | tail -1)"
[[ -n "$qemu" ]] || { echo "QEMU is missing: python \$IDF_PATH/tools/idf_tools.py install qemu-riscv32" >&2; exit 1; }
mkdir -p "$work"
[[ "$root/port/passport/sdkconfig.perf" -nt "$work/sdkconfig" ]] && rm -f "$work/sdkconfig"     # settings only apply to a new one
export SDKCONFIG_DEFAULTS="$root/port/passport/sdkconfig.defaults;$root/port/passport/sdkconfig.perf"
files="$(printf '%s\n' engine/src/*.c "games/$name"/*.c | cksum | cut -d' ' -f1)"      # a file more or less: idf.py then lists them again
idf.py -C port/passport -B "$work" -D "SDKCONFIG=$work/sdkconfig" -D "SU_GAME=$name" -D "SU_LANG=${SU_LANG:-zh}" -D "SU_FILES=$files" -D SU_PERF=1 build > "$work/build.log" 2>&1 || { grep -E "error|Error" "$work/build.log" | head; exit 1; }
(cd "$work" && python -m esptool --chip esp32c3 merge_bin --fill-flash-size 8MB -o flash.bin @flash_args > /dev/null)
: > "$work/serial.txt"
"$qemu" -nographic -machine esp32c3 -icount shift=3,align=off,sleep=off -drive "file=$work/flash.bin,if=mtd,format=raw" -serial "file:$work/serial.txt" -monitor none < /dev/null > "$work/qemu.log" 2>&1 & pid=$!
trap 'kill $pid 2>/dev/null || true' EXIT
for _ in $(seq 900); do
    if grep -q -E "PERF end|PERF bad|Guru|abort\(\)" "$work/serial.txt"; then break; fi
    kill -0 $pid 2>/dev/null || break
    sleep 0.2
done
grep PERF "$work/serial.txt" || { tail -20 "$work/serial.txt" "$work/qemu.log"; exit 1; }
grep -q "PERF end" "$work/serial.txt"
