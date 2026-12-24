#!/usr/bin/env bash
# Keep the selected compiler family/version and signed Ubuntu package chain.
set -euo pipefail

case "${1:-}" in
  compiler|sanitizers|assurance) ;;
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

bash "$(dirname "$0")/install_ubuntu_packages.sh" "$1"

if ! ready "$1"; then
  echo "Required Clang 19 toolchain or sanitizer runtime unavailable." >&2
  exit 1
fi
report
