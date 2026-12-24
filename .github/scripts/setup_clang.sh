#!/usr/bin/env bash
# Keep the selected compiler family/version and signed Ubuntu package chain.
set -euo pipefail

case "${1:-}" in
  compiler) packages=(clang-19) ;;
  sanitizers) packages=(clang-19 libclang-rt-19-dev) ;;
  assurance) packages=(clang-19 libclang-rt-19-dev llvm-19) ;;
  *) echo "Usage: setup_clang.sh compiler|sanitizers|assurance" >&2; exit 2 ;;
esac

work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

ready() {
  local driver version
  for driver in clang-19 clang++-19; do
    command -v "$driver" >/dev/null || return 1
    version=$("$driver" --version) || return 1
    [[ "$version" =~ clang[[:space:]]version[[:space:]]19\. ]] || return 1
  done
  if [[ "$1" == sanitizers || "$1" == assurance ]]; then
    # Link a real ASan/UBSan program to establish runtime availability.
    printf 'int main() { return 0; }\n' |
      clang++-19 -x c++ - -fsanitize=address,undefined -o "$work/sanitizer-probe" ||
      return 1
  fi
  if [[ "$1" == assurance ]]; then
    for driver in llvm-cov-19 llvm-profdata-19; do
      command -v "$driver" >/dev/null || return 1
      version=$("$driver" --version) || return 1
      [[ "$version" =~ LLVM[[:space:]]version[[:space:]]19\. ]] || return 1
    done
    printf '#include <stddef.h>\n#include <stdint.h>\nextern "C" int LLVMFuzzerTestOneInput(const uint8_t*, size_t) { return 0; }\n' |
      clang++-19 -x c++ - -fsanitize=fuzzer,address,undefined -o "$work/fuzzer-probe" ||
      return 1
  fi
}

report() {
  clang-19 --version
  clang++-19 --version
  echo "Clang preparation completed in $SECONDS seconds."
}

if ready "$1"; then
  echo "Reusing available Clang 19 toolchain."
  report
  exit 0
fi

# This preparation is used only by the Ubuntu 24.04 x64 runner.
. /etc/os-release
if [[ "$ID" != ubuntu || "$VERSION_ID" != 24.04 ||
      "$(dpkg --print-architecture)" != amd64 ]]; then
  echo "Unsupported runner for Clang 19 package preparation." >&2
  exit 1
fi

# Limit downloads to the official Ubuntu archive and signing key. Do not
# modify system sources, disable signature checks, or trust shared caches.
sources="$work/ubuntu.list"
options=(
  -o "Dir::Etc::sourcelist=$sources"
  -o "Dir::Etc::sourceparts=-"
  -o "APT::Get::List-Cleanup=false"
  -o "APT::Update::Error-Mode=any"
  -o "Acquire::Languages=none"
  -o "Acquire::Retries=1"
  -o "Acquire::http::Timeout=15"
  -o "Acquire::https::Timeout=15"
)
fetch_packages() {
  local archive=$1 security=$2
  local signed_by=/usr/share/keyrings/ubuntu-archive-keyring.gpg
  printf 'deb [signed-by=%s] %s noble main universe\n' "$signed_by" "$archive" >"$sources"
  printf 'deb [signed-by=%s] %s noble-updates main universe\n' "$signed_by" "$archive" >>"$sources"
  printf 'deb [signed-by=%s] %s noble-security main universe\n' "$signed_by" "$security" >>"$sources"
  echo "Fetching Clang 19 packages from $archive"
  # Bound network transfers separately, before any dpkg installation.
  timeout --kill-after=5s 75s sudo apt-get "${options[@]}" update &&
    timeout --kill-after=5s 120s sudo apt-get "${options[@]}" \
      --download-only -y --no-install-recommends install "${packages[@]}"
}

if ! fetch_packages https://archive.ubuntu.com/ubuntu/ https://security.ubuntu.com/ubuntu/; then
  echo "Primary archive preparation failed; trying Ubuntu Azure mirror once." >&2
  fetch_packages http://azure.archive.ubuntu.com/ubuntu/ http://azure.archive.ubuntu.com/ubuntu/
fi

# Install only after a successful authenticated download. No further network
# fetch and no retry of a partly completed dpkg operation.
sudo apt-get "${options[@]}" --no-download -y --no-install-recommends install "${packages[@]}"

if ! ready "$1"; then
  echo "Required Clang 19 toolchain or sanitizer runtime unavailable." >&2
  exit 1
fi
report
