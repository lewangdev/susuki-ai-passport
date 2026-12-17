#!/usr/bin/env bash
# Everything that can be checked without a device. Each step is independent, so as many run at once as there are processors.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp="$(mktemp -d "${TMPDIR:-/tmp}/susuki-test.XXXXXX")"; trap 'rm -rf -- "$tmp"' EXIT
failed=0
most="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)"
step() { local name="$1"; shift; while (( $(jobs -rp | wc -l) >= most )); do sleep 0.05; done; ( if "$@" > "$tmp/$name.log" 2>&1; then echo "PASS  $name"; else echo "FAIL  $name"; grep -E "FAIL|rror" "$tmp/$name.log" | head -8 | sed 's/^/      /'; touch "$tmp/failed"; fi ) & }

engine() {
    "${CC:-cc}" -std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined -Iengine/include -Iengine/src -Ibuild/template tests/test_engine.c engine/src/*.c -lm -o "$tmp/engine"
    "$tmp/engine" build/template/pack.bin
}
same_twice() {        # the same seed gives the same pictures and sound
    local a b; a="$("build/$1/play" "build/$1/pack.bin" --bench | grep hash)"; b="$("build/$1/play" "build/$1/pack.bin" --bench | grep hash)"; [[ "$a" == "$b" ]]
}
replay() {            # recorded keys give the recorded run. night-post: the template needs none to be pressed for long
    "build/$1/play" "build/$1/pack.bin" --ticks 1500 --record "$tmp/keys" | grep hash > "$tmp/a"
    "build/$1/play" "build/$1/pack.bin" --ticks 1500 --keys "$tmp/keys" | grep hash > "$tmp/b"; cmp "$tmp/a" "$tmp/b"
}
packs_bad() {         # the packer refuses what would only show on the device
    local g="$tmp/games/x"; mkdir -p "$tmp/games"; cp -R games/template "$g"; printf 'static const char *s = "\xf0\xa0\x80\x80";\n' >> "$g/game.c"
    ! node tools/pack.js "$g" --out "$tmp/x" || return 1
    cp games/template/game.c "$g/"; echo '?' >> "$g/meadow.txt"; ! node tools/pack.js "$g" --out "$tmp/x" || return 1
}
borrows_art() {       # a game can use what another one has drawn, and the catalogue names it
    local g="$tmp/borrow/x"; mkdir -p "$tmp/borrow"; cp -R games/template "$g"
    sed -i.bak 's/"id": "lantern", "size": 2/"id": "lamp-post-hd"/' "$g/art.json"; grep -q lamp-post-hd "$g/art.json"
    node tools/pack.js "$g" --out "$tmp/borrowed" && ./susuki art lamp | grep -q lamp-post-hd
}
languages() { if grep -q "SU_T(" "games/$1"/*.c; then echo zh en; else echo zh; fi; }       # no SU_T: the game is only in Chinese
all_english() {       # every Chinese word of the game has its English one: the 95 Latin letters are all it packs
    SU_LANG=en node tools/pack.js "games/$1" --out "$tmp/en-$1" | grep -q " 95 letters"
}
new_game() {          # ./susuki new, in a copy of the repository
    mkdir "$tmp/copy"; cp -R susuki engine port tools fonts assets "$tmp/copy/"; mkdir "$tmp/copy/games"; cp -R games/template "$tmp/copy/games/"
    (cd "$tmp/copy" && ./susuki new moon-garden && ./susuki bench moon-garden && grep -q '"moongarden"' games/moon-garden/game.c && ! ./susuki new moon-garden && ! ./susuki new ../x)
}

export SU_LANG=zh
# An old program must not stand in for one that does not build.
for g in $(ls games); do for l in $(languages "$g"); do b="$g"; [[ $l == zh ]] || b="$g-en"; rm -f "build/$b/play"; ( SU_LANG=$l ./susuki bench "$g" --ticks 2 > /dev/null 2>&1 || true ) & done; done; wait
for g in $(ls games); do for l in $(languages "$g"); do b="$g"; [[ $l == zh ]] || b="$g-en"; [[ -x "build/$b/play" ]] || { echo "FAIL  $b does not build"; SU_LANG=$l ./susuki bench "$g" --ticks 2; exit 1; }; done; done
step engine engine
step replay replay night-post
step packer-refuses-bad-input packs_bad
step new-game new_game
step borrows-art borrows_art
for g in $(ls games); do [[ "$(languages "$g")" == *en ]] || continue; step "$g-en-has-no-chinese" all_english "$g"; step "$g-en" "build/$g-en/play" "build/$g-en/pack.bin" --bench; done
for g in $(ls games); do step "$g-same-twice" same_twice "$g"; for s in 1 2 3; do step "$g-seed-$s" "build/$g/play" "build/$g/pack.bin" --bench --seed "$s"; done; done
for g in $(ls games); do        # the scenes a game names itself: games/NAME/tests.txt
    [[ -f "games/$g/tests.txt" ]] || continue
    while read -r name options; do [[ -z "$name" || "$name" == \#* ]] || step "$g-$name" "build/$g/play" "build/$g/pack.bin" --bench $options; [[ -z "$name" || "$name" == \#* || "$(languages "$g")" != *en ]] || step "$g-en-$name" "build/$g-en/play" "build/$g-en/pack.bin" --bench $options; done < "games/$g/tests.txt"
done
wait
[[ ! -e "$tmp/failed" ]] || failed=1
(( failed )) && echo "Tests: FAIL" || echo "Tests: PASS"
exit $failed
