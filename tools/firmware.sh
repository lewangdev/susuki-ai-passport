#!/usr/bin/env bash
# Builds games/NAME for the device and checks the image. ./susuki firmware NAME sets up the tools and calls this.
set -euo pipefail
cd "$(dirname "$0")/.."
name="$1"; root="$PWD"; tail=""; [[ "${SU_LANG:-zh}" != en ]] || tail="-en"
out="$root/build/$name$tail"; work="$out/idf"; demo="${SU_DEMO:-}"
[[ -z "$demo" ]] || { out="$out/demo"; work="$out/idf"; }        # the stand-in player plays; kept apart from the real one
mkdir -p "$work"
export SDKCONFIG_DEFAULTS="$root/port/passport/sdkconfig.defaults"
files="$(printf '%s\n' engine/src/*.c "games/$name"/*.c | cksum | cut -d' ' -f1)"      # a file more or less: idf.py then lists them again
idf.py -C port/passport -B "$work" -D "SDKCONFIG=$work/sdkconfig" -D "SU_GAME=$name" -D "SU_LANG=${SU_LANG:-zh}" -D "SU_FILES=$files" -D "SU_DEMO=$demo" build > "$out/firmware.log" 2>&1 || { grep -E "error|Error|undefined" "$out/firmware.log" | head -20; echo "The whole log is in ${out#"$root"/}/firmware.log" >&2; exit 1; }
! grep -E "warning:" "$out/firmware.log" | grep -E "/(engine|games|port/passport/main)/" || { echo "Warnings in our own code." >&2; exit 1; }
idf.py -C port/passport -B "$work" merge-bin -o "$work/FoloToy-AI-Passport-full.bin" >> "$out/firmware.log" 2>&1
PYTHONDONTWRITEBYTECODE=1 python3 tools/verify_firmware.py "$work"
cp "$work/FoloToy-AI-Passport-full.bin" "$work/FoloToy-AI-Passport.bin" "$out/"
app=$(wc -c < "$out/FoloToy-AI-Passport.bin")
# Devices in use keep contacts, identity and fonts from 0x600000 on: an app below that can be written beside them.
(( app <= 0x5f0000 )) || { echo "The app is $app bytes; it must stay under 6,225,920." >&2; exit 1; }
idf.py -C port/passport -B "$work" size 2>/dev/null | grep -E "DIRAM|\.bss|\.data|IRAM|Flash|Total image" || true
echo "Firmware: ${out#"$root"/}/FoloToy-AI-Passport-full.bin"
