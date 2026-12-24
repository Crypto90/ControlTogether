#!/bin/bash
# OpenSSL for the AppImages where the system has none of version 3 (the x86_64 image's Ubuntu 20.04): from its source,
# the version the phones' apps have (mobile/android/scripts/build-openssl.sh, mobile/ios/scripts/build-core.sh), its
# SHA-256 the one its release has. The app, libdatachannel, curl and FFmpeg are built with it, and Qt's TLS opens it by
# its name (libssl.so.3), so everything in an AppImage uses this one. Run by scripts/build-appimage.sh, before all others.
#
#   scripts/build-openssl.sh <work folder>

cd $(dirname "${BASH_SOURCE[0]}")/.. || exit 1
cd "./$1" || exit 1

OPENSSL_VERSION=3.5.10
OPENSSL_SHA256=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
# (GitHub is away for a moment now and then: tried again for about two minutes)
AGAIN=(--retry 8 --retry-connrefused --retry-delay 15 --connect-timeout 20)

if pkg-config --atleast-version=3 openssl
then
    echo "== OpenSSL $(pkg-config --modversion openssl) (the system's)"
    exit 0
fi

echo "== OpenSSL $OPENSSL_VERSION (the system's is $(pkg-config --modversion openssl || echo missing))"
# The system's headers go, so that nothing is built with them; its library stays for the system's own programs
if dpkg -s libssl-dev >/dev/null 2>&1
then
    DEBIAN_FRONTEND=noninteractive apt-get remove -y -qq libssl-dev >/dev/null || exit 1
fi
(
    # The certificates where the system has them (/etc/ssl/certs), but not its openssl.cnf: that one is for its own OpenSSL
    curl -fsSL "${AGAIN[@]}" -o openssl.tar.gz "https://github.com/openssl/openssl/releases/download/openssl-$OPENSSL_VERSION/openssl-$OPENSSL_VERSION.tar.gz" \
        && echo "$OPENSSL_SHA256  openssl.tar.gz" | sha256sum -c - \
        && tar xf openssl.tar.gz && cd "openssl-$OPENSSL_VERSION" \
        && ./Configure --prefix=/usr --libdir="lib/$(gcc -print-multiarch)" --openssldir=/etc/ssl \
            shared no-tests no-apps no-docs no-autoload-config >openssl.log 2>&1 \
        && make -j"${NINJA_JOBS:-$(nproc)}" >>openssl.log 2>&1 && make install_sw >>openssl.log 2>&1 \
        && install -D -m 644 LICENSE.txt /usr/share/doc/openssl3/copyright \
        || { tail -20 openssl.log 2>/dev/null; exit 1; }
) || exit 1
ldconfig
pkg-config --exact-version="$OPENSSL_VERSION" openssl || { echo "error: OpenSSL $OPENSSL_VERSION did not build" >&2; exit 1; }
