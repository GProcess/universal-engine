#!/usr/bin/env bash
# Task 122. The only administrative phase prepares a disposable hosted VM.
set -euo pipefail
[[ $# == 2 && $EUID != 0 && ${GITHUB_ACTIONS:-} == true &&
   ${RUNNER_ENVIRONMENT:-} == github-hosted && ${RUNNER_OS:-} == Linux &&
   ${RUNNER_ARCH:-} == X64 && ${GITHUB_REPOSITORY:-} == GProcess/universal-engine &&
   ${GITHUB_JOB:-} == qualify ]] ||
    { echo "Expected the disposable Ubuntu optional-product job." >&2; exit 1; }
grep -qx 'ID=ubuntu' /etc/os-release
grep -qx 'VERSION_ID="24.04"' /etc/os-release
case "${GITHUB_EVENT_NAME:-}" in
    pull_request)
        [[ $(jq -er '.pull_request.head.repo.full_name' "$GITHUB_EVENT_PATH") == "$GITHUB_REPOSITORY" ]]
        [[ $(jq -er '.pull_request.base.ref' "$GITHUB_EVENT_PATH") == main ]]
        ;;
    push|workflow_dispatch) [[ $GITHUB_REF == refs/heads/main ]] ;;
    *) exit 1 ;;
esac
[[ $(git rev-parse HEAD) == "$GITHUB_SHA" ]]
build=$1
prefix=$2
stage=$(mktemp -d /tmp/ue-ti122.XXXXXXXXXX)
trap 'rm -rf -- "$stage"' EXIT
# Stage as the runner. Do not pass checkout access, workflow credentials,
# an ambient library path or the runner's sudo-capable identity to the tests.
for file in ue_linux_tool_operation_tests ue_linux_tool_measure_allocation ue_linux_tool_child; do
    install -m 0555 "$build/$file" "$stage/$file"
    cmp "$build/$file" "$stage/$file"
done
install -m 0444 "$prefix/lib/libcrypto.so.3" "$stage/libcrypto.so.3"
cmp "$prefix/lib/libcrypto.so.3" "$stage/libcrypto.so.3"
install -m 0444 "$prefix/ssl/openssl.cnf" "$stage/openssl.cnf"
mkdir "$stage/modules"
cp -R "$prefix/lib/ossl-modules/." "$stage/modules/"
chmod 0755 "$stage"
(cd "$stage" && sha256sum ue_linux_tool_* libcrypto.so.3)
echo "Linux tool qualification revision=$GITHUB_SHA kernel=$(uname -r)"

# In a fresh VM use a dedicated unused numeric identity. Only the trusted
# bootstrap moves itself. No product, build output or test runs as root.
cd /
sudo -n /usr/bin/env -i PATH=/usr/sbin:/usr/bin:/sbin:/bin /bin/bash -seu -- "$stage" <<'PREPARE'
set -o pipefail
[[ $EUID == 0 && $(stat -fc %T /sys/fs/cgroup) == cgroup2fs ]]
[[ $1 =~ ^/tmp/ue-ti122\.[[:alnum:]]{10}$ ]]
uid=59999
if getent passwd "$uid" || getent group "$uid" || pgrep -u "$uid" >/dev/null; then
    echo "Dedicated fixture identity unavailable." >&2
    exit 1
fi
parent=/sys/fs/cgroup/ue-ti122
leaf=$parent/tool
grep -qw pids /sys/fs/cgroup/cgroup.subtree_control
mkdir "$parent"
echo +pids > "$parent/cgroup.subtree_control"
mkdir "$parent/host" "$leaf"
echo 2 > "$leaf/pids.max"
echo "$$" > "$parent/host/cgroup.procs"
# The common ancestor needs migration permission for CLONE_INTO_CGROUP.
# It cannot take processes with the domain controller enabled. The host
# sibling stays root-only. No create permission or writable ancestor above.
for f in "$parent/cgroup.procs" "$leaf/cgroup.procs" "$leaf/cgroup.kill"; do
    chgrp "$uid" "$f"
    chmod g+w "$f"
done
[[ $(cat "$parent/cgroup.subtree_control") == pids && $(cat "$leaf/pids.max") == 2 ]]
device=$(stat -c %d "$leaf")
inode=$(stat -c %i "$leaf")
# Drop all privilege before accessing anything from the staged build.
exec /usr/bin/setpriv --reuid="$uid" --regid="$uid" --clear-groups --no-new-privs \
    --inh-caps=-all --ambient-caps=-all --bounding-set=-all -- \
    /bin/bash -euc '
        set -o pipefail
        [[ $UID == 59999 && $EUID == "$UID" && $(id -G) == 59999 ]]
        grep -Eq "^NoNewPrivs:[[:space:]]+1$" /proc/self/status
        [[ $(grep -Ec "^Cap(Inh|Prm|Eff|Bnd|Amb):[[:space:]]+0+$" /proc/self/status) == 5 ]]
        [[ $(cat /proc/self/cgroup) == 0::/ue-ti122/host ]]
        cd "$1" || exit 1
        export LD_LIBRARY_PATH=$PWD OPENSSL_CONF=$PWD/openssl.cnf OPENSSL_MODULES=$PWD/modules
        leaf=$2
        parent=${leaf%/*}
        [[ -w $leaf/cgroup.procs && -w $leaf/cgroup.kill && -w $parent/cgroup.procs ]]
        for path in /sys/fs/cgroup/cgroup.procs "$parent" "$parent/host/cgroup.procs" \
                    "$leaf" "$leaf/pids.max" "$leaf/cgroup.subtree_control"; do
            [[ ! -w $path ]]
        done
        echo "Dedicated UID, empty capability sets, no-new-privileges and sibling controls verified."
        for role in ue_linux_tool_operation_tests ue_linux_tool_measure_allocation; do
            [[ $(stat -c %d "$leaf") == "$3" && $(stat -c %i "$leaf") == "$4" ]]
            [[ $(cat "$leaf/pids.current") == 0 ]]
            "./$role" --hosted-leaf "$leaf" "$3" "$4"
            [[ $(cat "$leaf/pids.current") == 0 && -z $(cat "$leaf/cgroup.procs") ]]
            grep -qx "populated 0" "$leaf/cgroup.events"
            [[ $(cat "$leaf/pids.max") == 2 ]]
            echo "Verified empty leaf after $role."
        done
    ' ue-host "$1" "$leaf" "$device" "$inode"
PREPARE
