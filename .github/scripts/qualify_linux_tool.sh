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
grep -qw pids /sys/fs/cgroup/cgroup.subtree_control
mkdir "$parent"
echo +pids > "$parent/cgroup.subtree_control"
mkdir "$parent/host"
echo "$$" > "$parent/host/cgroup.procs"
[[ $(cat "$parent/cgroup.subtree_control") == pids ]]
# One clean measurement leaf plus one exclusive destination per stop case.
# Never clone back into a destination after cgroup.kill (Linux 8e3599202166).
# The host sibling, directories and controller settings stay root-only.
chgrp "$uid" "$parent/cgroup.procs"
chmod g+w "$parent/cgroup.procs"
provisions=()
for name in measure requested deadline recovery output refusal; do
    leaf=$parent/$name
    mkdir "$leaf"
    echo 2 > "$leaf/pids.max"
    for f in "$leaf/cgroup.procs" "$leaf/cgroup.kill"; do
        chgrp "$uid" "$f"
        chmod g+w "$f"
    done
    device=$(stat -c %d "$leaf")
    inode=$(stat -c %i "$leaf")
    provisions+=("$leaf" "$device" "$inode")
done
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
        shift
        [[ $# == 18 ]]
        verify_leaves() {
            local name leaf parent path members
            for name in measure requested deadline recovery output refusal; do
                leaf=$1
                parent=${leaf%/*}
                [[ $leaf == "/sys/fs/cgroup/ue-ti122/$name" ]]
                [[ $(stat -c %d "$leaf") == "$2" && $(stat -c %i "$leaf") == "$3" ]]
                [[ -w $leaf/cgroup.procs && -w $leaf/cgroup.kill && -w $parent/cgroup.procs ]]
                for path in /sys/fs/cgroup/cgroup.procs "$parent" "$parent/host/cgroup.procs" \
                            "$leaf" "$leaf/pids.max" "$leaf/cgroup.subtree_control"; do
                    [[ ! -w $path ]]
                done
                members=$(cat "$leaf/cgroup.procs")
                [[ $(cat "$leaf/pids.current") == 0 && -z $members ]]
                grep -qx "populated 0" "$leaf/cgroup.events"
                [[ $(cat "$leaf/pids.max") == 2 ]]
                shift 3
            done
            [[ $# == 0 ]]
        }
        verify_leaves "$@"
        echo "Dedicated UID, empty capability sets, no-new-privileges and sibling controls verified."
        ./ue_linux_tool_operation_tests --hosted-leaves "$@"
        verify_leaves "$@"
        echo "Verified six empty leaves after ue_linux_tool_operation_tests."
        ./ue_linux_tool_measure_allocation --hosted-leaf "$1" "$2" "$3"
        verify_leaves "$@"
        echo "Verified six empty leaves after ue_linux_tool_measure_allocation."
    ' ue-host "$1" "${provisions[@]}"
PREPARE
