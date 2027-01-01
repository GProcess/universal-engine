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
LC_ALL=C.UTF-8 gpg --no-options --display-charset utf-8 --homedir "$work/gnupg" --batch --no-auto-key-retrieve --status-fd 1 --verify "$archive.asc" "$archive" > signature-status.raw
# GnuPG status payloads may include non-UTF-8 user IDs. Preserve every status
# record and represent non-UTF-8 bytes visibly; the existing verifier still
# requires the exact ASCII VALIDSIG fingerprint and rejects failure statuses.
python3 -c 'from pathlib import Path; Path("signature-status.txt").write_text(Path("signature-status.raw").read_bytes().decode("utf-8", "backslashreplace"), encoding="utf-8")'
python3 -B "$script/openssl_artifact.py" signature signature-status.txt
tar -xf "$archive"
cd "openssl-$version"
perl Configure linux-x86_64 shared no-tests --release --prefix="$work/installed" --openssldir="$work/installed/ssl" --libdir=lib
# Preserve verbose provider build output separately, keeping analyzer job
# receipts within the existing bounded provider-log reader.
if ! make -j2 build_sw > "$work/build.log" 2>&1; then
    tail -n 100 "$work/build.log" >&2
    exit 1
fi
if ! make install_sw install_ssldirs > "$work/install.log" 2>&1; then
    tail -n 100 "$work/install.log" >&2
    exit 1
fi
printf 'Authenticated OpenSSL build and installation succeeded.\n'
cp LICENSE.txt "$work/installed/LICENSE.txt"
LD_LIBRARY_PATH="$work/installed/lib" "$work/installed/bin/openssl" version -a
sha256sum "$work/installed/lib/libcrypto.so.3"
