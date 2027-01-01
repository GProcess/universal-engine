#!/usr/bin/env bash
# Explicit hosted qualification only, never invoked from product configuration.
set -euo pipefail
test "$GITHUB_ACTIONS" = true
test "$RUNNER_ENVIRONMENT" = github-hosted
test "$RUNNER_ARCH" = X64
test "$(id -u)" -ne 0
test "$#" -eq 1
script="$(cd "$(dirname "$0")" && pwd)"
mkdir -- "$1"
cd -- "$1"
work="$PWD"
version=3.5.10
archive="openssl-$version.tar.gz"
url="https://github.com/openssl/openssl/releases/download/openssl-$version/$archive"
curl --fail --location --proto '=https' --proto-redir '=https' --max-time 120 --output "$archive" "$url"
curl --fail --location --proto '=https' --proto-redir '=https' --max-time 30 --output "$archive.asc" "$url.asc"
curl --fail --location --proto '=https' --proto-redir '=https' --max-time 30 --output pubkeys.asc https://www.openssl-library.org/source/pubkeys.asc
python3 -B "$script/openssl_artifact.py" source "$archive" "$archive.asc"
mkdir -m 700 gnupg
gpg --no-options --homedir "$work/gnupg" --batch --no-auto-key-retrieve --import pubkeys.asc
gpg --no-options --homedir "$work/gnupg" --batch --no-auto-key-retrieve --status-fd 1 --verify "$archive.asc" "$archive" > signature-status.txt
python3 -B "$script/openssl_artifact.py" signature signature-status.txt
tar -xf "$archive"
cd "openssl-$version"
perl Configure linux-x86_64 shared no-tests --release --prefix="$work/installed" --openssldir="$work/installed/ssl" --libdir=lib
make -j2 build_sw
make install_sw install_ssldirs
cp LICENSE.txt "$work/installed/LICENSE.txt"
LD_LIBRARY_PATH="$work/installed/lib" "$work/installed/bin/openssl" version -a
sha256sum "$work/installed/lib/libcrypto.so.3"
