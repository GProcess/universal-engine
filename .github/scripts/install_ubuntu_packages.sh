#!/usr/bin/env bash
# Shared by the hosted Clang and OpenSSL checks. Accept only known profiles.
set -euo pipefail

case "${1:-}" in
  compiler) packages=(clang-19) ;;
  sanitizers) packages=(clang-19 libclang-rt-19-dev) ;;
  assurance) packages=(clang-19 libclang-rt-19-dev llvm-19) ;;
  openssl) packages=(libssl-dev libssl3t64 openssl) ;;
  *) echo "Unsupported Ubuntu package profile." >&2; exit 2 ;;
esac

# This preparation is used only by the Ubuntu 24.04 x64 runner.
. /etc/os-release
if [[ "$ID" != ubuntu || "$VERSION_ID" != 24.04 ||
      "$(dpkg --print-architecture)" != amd64 ]]; then
  echo "Unsupported runner for qualification package preparation." >&2
  exit 1
fi

# USN-9466-1 fixes are identified by Ubuntu revision, not upstream version.
check_openssl() {
  local package revision result current=0
  for package in "${packages[@]}"; do
    [[ "$(dpkg-query -W -f='${db:Status-Status}' "$package")" == installed ]] || exit 1
    revision=$(dpkg-query -W -f='${Version}' "$package") || exit 1
    [[ -n "$revision" ]] || exit 1
    printf 'Ubuntu package %s=%s\n' "$package" "$revision"
    if dpkg --compare-versions "$revision" ge 3.0.13-0ubuntu3.18; then
      continue
    else
      result=$?
      if [[ $result != 1 ]]; then exit "$result"; fi
      current=1
    fi
  done
  return "$current"
}

if [[ "$1" == openssl ]]; then
  dpkg-query -W -f='${binary:Package}=${Version}\n' libc6 libgcc-s1 libstdc++6
  if check_openssl; then exit 0; fi
fi

work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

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
  echo "Fetching qualification packages from $archive"
  # Bound network transfers separately, before any dpkg installation.
  timeout --kill-after=5s 75s sudo apt-get "${options[@]}" update &&
    timeout --kill-after=5s 120s sudo apt-get "${options[@]}" \
      --download-only -y --no-remove --no-install-recommends install "${packages[@]}"
}

if ! fetch_packages https://archive.ubuntu.com/ubuntu/ https://security.ubuntu.com/ubuntu/; then
  echo "Primary archive preparation failed; trying Ubuntu Azure mirror once." >&2
  fetch_packages http://azure.archive.ubuntu.com/ubuntu/ http://azure.archive.ubuntu.com/ubuntu/
fi

# Install only after a successful authenticated download. No further network
# fetch and no retry of a partly completed dpkg operation.
sudo apt-get "${options[@]}" --no-download -y --no-remove --no-install-recommends install "${packages[@]}"

if [[ "$1" == openssl ]] && ! check_openssl; then
  echo "Ubuntu OpenSSL packages do not satisfy USN-9466-1." >&2
  exit 1
fi
