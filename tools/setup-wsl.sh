#!/bin/bash
# psp5 – made by 08Weber
# Installerar pspdev-verktygskedjan + psp-cfw-sdk i WSL-distron "pspdev".
# Kör från Windows:  wsl -d pspdev -u root -- bash /mnt/c/path/to/psp5/tools/setup-wsl.sh
set -e
PSPDEV_VERSION=v20261001
export PSPDEV=/usr/local/pspdev

if [ ! -x "$PSPDEV/bin/psp-gcc" ]; then
    echo "== Laddar ner pspdev $PSPDEV_VERSION"
    curl -fsSL -o /tmp/pspdev.tgz \
        "https://github.com/pspdev/pspdev/releases/download/$PSPDEV_VERSION/pspdev-ubuntu-latest-x86_64.tar.gz"
    tar -xzf /tmp/pspdev.tgz -C /usr/local
    rm /tmp/pspdev.tgz
fi

cat > /etc/profile.d/pspdev.sh <<'EOF'
export PSPDEV=/usr/local/pspdev
export PATH=$PATH:$PSPDEV/bin
EOF
. /etc/profile.d/pspdev.sh

if command -v apt-get >/dev/null 2>&1; then
    missing=0
    for pkg in psp-cfw-sdk libpng libintrafont zlib jpeg; do
        compgen -G "$PSPDEV/var/lib/pacman/local/${pkg}-*" >/dev/null || missing=1
    done
    if [ "$missing" -eq 1 ] && ! psp-pacman -V >/dev/null 2>&1; then
        echo "== Installerar systembibliotek för pspdev"
        apt-get update -qq
        apt-get install -y -qq libarchive-dev libgpgme-dev libcurl4-openssl-dev
    fi
fi

echo "== Verktygskedja"
psp-gcc --version | head -1

echo "== Paket"
for pkg in psp-cfw-sdk libpng libintrafont zlib jpeg; do
    if compgen -G "$PSPDEV/var/lib/pacman/local/${pkg}-*" >/dev/null || psp-pacman -Q "$pkg" >/dev/null 2>&1; then
        echo "$pkg: redan installerat"
    else
        psp-pacman -S --noconfirm "$pkg"
    fi
done
