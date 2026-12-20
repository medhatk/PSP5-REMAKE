#!/bin/sh
# Host unit tests for home_plugin/main.c run_home_menu() volume & mute state machine.
# Run: sh tools/tests/home_vol/run.sh
set -e
here=$(cd "$(dirname "$0")" && pwd)
hp="$here/../../../home_plugin"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

SAN=""
if echo 'int main(void){return 0;}' | cc -x c - -fsanitize=address,undefined -fno-sanitize-recover=all -o "$out/san_check" 2>/dev/null; then
    SAN="-fsanitize=address,undefined -fno-sanitize-recover=all"
fi

cc -std=gnu99 -g -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function $SAN \
   -I "$here/inc" -I "$hp" \
   "$here/test.c" "$hp/menu_ui.c" "$hp/fb.c" -o "$out/test"
"$out/test"
