#!/bin/bash
# psp5 – made by 08Weber
# Bygger launchern i WSL och lägger resultatet i dist/PSP/GAME/PSP5 (ARK-5-versionen)
# eller dist-ark4/PSP/GAME/PSP5 (ARK-4-versionen, "ark4").
# Båda fungerar också på PSP Go – psp5 känner själv av internminnet (ef0:).
# Från Windows (this checkout):  wsl -d Ubuntu-24.04 -- bash /mnt/d/psp5_enhance/tools/build.sh [ark4|test|clean]
set -e
if [ -f /etc/profile.d/pspdev.sh ]; then
    . /etc/profile.d/pspdev.sh
elif [ -n "${PSPDEV:-}" ] && [ -d "$PSPDEV/bin" ]; then
    export PATH="$PSPDEV/bin:$PATH"
fi
cd "$(dirname "$0")/.."

build_home_plugin() {
    make -C home_plugin clean >/dev/null
    make -C home_plugin -j"$(nproc)"
    python3 tools/bin2h.py home_plugin/psp5_home.prx src/home_prx_data.h
}

if [ "$1" = "test" ]; then
    # testbygge med skriptat testläge (src/testrun.c) – hamnar i dist-test/
    build_home_plugin
    make clean >/dev/null
    make -j"$(nproc)" EXTRA=-DPSP5_TEST
    mkdir -p dist-test/PSP/GAME/PSP5
    cp EBOOT.PBP dist-test/PSP/GAME/PSP5/EBOOT.PBP
    make clean >/dev/null
    ls -l dist-test/PSP/GAME/PSP5/EBOOT.PBP
    exit 0
fi

if [ "$1" = "ark4" ]; then
    # ARK-4-versionen: byggs utan ARK-5:s ArkCtrl-bibliotek
    build_home_plugin
    make clean >/dev/null
    make -j"$(nproc)" ARK=4
    mkdir -p dist-ark4/PSP/GAME/PSP5
    cp EBOOT.PBP dist-ark4/PSP/GAME/PSP5/EBOOT.PBP
    make clean >/dev/null
    ls -l dist-ark4/PSP/GAME/PSP5/EBOOT.PBP
    exit 0
fi

if [ "$1" = "clean" ]; then
    make -C home_plugin clean
    make clean
    rm -rf dist dist-ark4 dist-test
    exit 0
fi

build_home_plugin
make clean >/dev/null # inga objektfiler från ett annat bygge (test/ARK-4)
make -j"$(nproc)"
mkdir -p dist/PSP/GAME/PSP5
cp EBOOT.PBP dist/PSP/GAME/PSP5/EBOOT.PBP
ls -l dist/PSP/GAME/PSP5/EBOOT.PBP
