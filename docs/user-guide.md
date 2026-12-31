# User Guide — CLI and Optional Host

Runtime includes the standalone command-line application. Host-enabled
packages add a separate on-demand executable. The SDK embeds the engine
in a compatible application. No service starts when you extract an archive.

## Install

Choose a Runtime or Complete archive matching the operating system,
architecture and native runtime. Verify its SHA-256 against the published
checksum through a trusted channel, then extract the archive to a directory
you control. Keep its relative directory structure.

See [Distribution Compatibility](distribution-compatibility.md) for
supported distribution tuples, runtime dependencies and integrity limits.
The examples below assume the default installation directories and that
the current working directory is the extracted installation prefix.

## Run

On Linux:

```sh
./bin/universal-engine --help
./bin/universal-engine --version
```

On Windows (PowerShell):

```powershell
.\bin\universal-engine.exe --help
.\bin\universal-engine.exe --version
```

The version command prints the executable version. Running the program
without arguments prints the same version. Compare it with the version in
`share/UniversalEngine/build-info.txt` and the selected archive name.

The supported command grammar is:

| Arguments | Behavior |
| --- | --- |
| None | Print version |
| `--help` | Print usage |
| `--version` | Print version |
| `read <path>` | Write the contents of the specified file to standard output |

Create a small text file named `example.txt` in the working directory,
then read it. On Linux:

```sh
./bin/universal-engine read example.txt
```

On Windows (PowerShell):

```powershell
.\bin\universal-engine.exe read example.txt
```

Quote paths containing spaces. Paths are resolved relative to the process
working directory unless an absolute path is supplied.

## First-run checks

After extraction, run the help and version commands above. On success
the version must match the selected archive and build metadata. Use a
small file you created yourself for the read example. Compare its text
with the output and check the successful exit status before continuing.

For a negative check, repeat the read command with a filename that does
not exist in the working directory. It must fail rather than report a
successful empty file. On Linux inspect the status with `echo $?`;
in PowerShell inspect `$LASTEXITCODE` immediately after the command.
Do not change permissions or elevate the process to turn a refusal into
success.

## Optional operational host

Start in a fresh host-enabled Runtime or Complete directory. The standard
host starts with an empty catalog. Configuration sets limits only. Run
these commands on Linux, or use the same paths with the executable's
`.exe` suffix in PowerShell.

```sh
./bin/universal-engine-host --version
./bin/universal-engine-host check --config ./share/UniversalEngine/examples/host/config.json
./bin/universal-engine-host list
```

Expect the matching host version, `Host check: OK` and
`No declared profiles.` respectively. Copy the example configuration
to a private working directory before editing it. Pass its path
explicitly with `--config`. No configuration is loaded automatically.

### Verify refusal before deployment

The first request asks for the number of 4096-byte blocks required
for 4097 bytes. The saved plan passes that count to a second operation
to compute the corresponding byte capacity.

```sh
./bin/universal-engine-host invoke --profile ue.capacity --request ./share/UniversalEngine/examples/host/block-count.json --outcome-schema 2
./bin/universal-engine-host compose --profile ue.capacity --plan ./share/UniversalEngine/examples/host/capacity-plan.json --request ./share/UniversalEngine/examples/host/capacity-request.json --outcome-schema 2
```

Both commands on this passive executable must exit with status 1 and
return JSON with `code` equal to `not_found`, phase `selection` and null
outputs. No producer is called. A separately admitted capacity deployment
can compute 2 blocks and 8192 bytes. Changing a profile name or editing a
request cannot supply approval.

| Observation | Action |
| --- | --- |
| Configuration refused | Check schema 1, UTF-8, size, duplicate fields and the selected file. |
| `not_found` or `denied` | Check the selected executable and deployment with the operator. Keep permissions unchanged. |
| `invalid_request` | Check the plan ID, contract versions and decimal input string. |
| Incomplete output, late reply or uncertain cleanup | Inspect independently observable effects before any retry. |

Check both exit status and the complete response. Keep paths, private
input and operator evidence out of shared diagnostics. For upgrades,
extract beside the current installation, retain the previous prefix,
check the version and run these probes again. Copy only compatible
user configuration after review. Renew deployment approval for changed
artifacts or trust conditions, including on rollback. Follow the
[removal instructions](distribution-compatibility.md#10-upgrade-removal-and-support)
to preserve user data.

### Explicit upgrade and rollback

1. Stop the foreground owner and observe its termination, not merely a
   drain or stop acknowledgement. If a service was explicitly registered,
   stop it through its supervisor and remove only that registration before
   selecting a different protected executable.
2. Keep the old prefix unchanged. Verify and extract the new archive
   beside it. Check the build revision as well as the version, because
   development revisions can share a version. Run the first-run and
   optional host checks from the selected prefix.
3. Keep the private checkpoint directory outside both installations.
   Inspect its confirmed generation without advancing it. Select the
   compatible host explicitly and resume only the expected generation.
   Do not send checkpoint commands or state to an older host that does not
   support the checkpoint feature.
4. To roll back, stop the selected owner, verify the previous executable
   and explicitly select it. Keep retained state untouched. A later
   compatible host may inspect it and resume after independent confirmation
   of the expected generation. Never restore grants, live sessions or
   an uncertain remote invocation from that state.
5. Remove only the stopped installation's files. Keep the checkpoint
   directory and reviewed operator configuration unless their removal is
   separately intended.

The originally published v1.2.0 predates the M11 checkpoint feature.
A successful rollback to that executable does not imply checkpoint
compatibility. Never promote an abandoned stage or repair invalid state
automatically.

## Prebuilt capacity deployment

Only a capacity-enabled Complete archive contains this optional feature.
Runtime and SDK need no capacity installation. Extract to a fresh prefix.
Keep the shipped `share/UniversalEngine/examples/host` files for the probes.

### Administrator preparation

1. Independently validate the archive provenance, revision in
   `share/UniversalEngine/build-info.txt`, platform, three file digests,
   launcher, working directory, OS import closure, loader configuration
   and process environment. Establish local storage, stable drive or mount
   mappings and exclusive control of deployment changes throughout use.
   Reject unreviewed dependencies, preload overrides or writable mappings.
   A matching digest alone cannot approve a program.
2. With the deployment stopped, copy exactly the three regular files from
   `share/UniversalEngine/capacity/` to the fixed location below. Use
   independent single-link files. Do not change system directory permissions.
   No links, reparse points, writable ancestors or operator replacement
   rights are permitted. Use one explicit operator at a time.
3. Recheck installed identities against the independent evidence. Create
   `deployment.approval` beside the protected files. Use the same owner
   and write protection. Do not ship the approval or embed secrets in it.

| Target | Deployment directory | Required protection |
| --- | --- | --- |
| glibc Linux x64 | `/var/lib/universal-engine-capacity` | Root owns the directory, host, native library, external executable and approval. Use 0755 for directories and executables, 0644 for library and approval. Use the non-root operator's decimal UID. |
| Windows x64 | `UniversalEngineCapacity` directly under the system x64 Program Files known folder on local fixed NTFS | Administrators own the directory and files. Grant full control only to Administrators and SYSTEM. Grant the selected account read and execute, with read only on the approval. Use its exact SID. Run without elevation or impersonation. |

Use ASCII, LF after every line including the last, no BOM or extra fields.
Replace the uppercase placeholders. Use the 40 lowercase hex source revision
and 64 lowercase hex SHA-256 values. The reference identifies the independent
review with 1–64 ASCII letters, digits, dots, underscores or hyphens.

```text
schema=2
revision=REVISION
host_sha256=HOST
native_sha256=NATIVE
external_sha256=EXTERNAL
operator=OPERATOR
approval=REFERENCE
receipt=off
```

### Operator checks

Use the absolute protected path of `universal-engine-capacity-host`
(`.exe` on Windows) in place of the passive host in the preceding commands.
Run `list` and check the `ue.capacity` declaration. A missing or mismatched
approval exposes no profile. The native-only `activate` command rejects
a mixed profile. Run `invoke` and `compose` with the explicit sample files
to verify 2 blocks and 8192 bytes respectively. Require complete cleanup
and one confirmed external success for composition.

### Optional receipt

Leave the switch off for computation. To authorize one create-new target,
stop the deployment and independently provision a private `receipt` child
directory. On Linux use operator ownership and mode 0700. On Windows use
Administrator group ownership, SYSTEM and Administrators full control,
no inherited public rights and only the selected SID for read, traversal
and file creation. Limit inherited operator write rights to files.
Keep the deployment itself protected. Renew the reviewed approval with
`receipt=on`. Use the same compose command with `receipt-plan.json` and
`receipt-request.json`. Inspect `receipt/capacity-receipt.txt` independently
for `capacity_bytes=8192` followed by LF. The host checks authority again
at execution and never overwrites. Failure may leave partial data.
Do not retry automatically.

For operator changes, upgrades, rollback or removal, stop all commands,
withdraw approval first and preserve private receipts separately. Review
the new identity and permissions before issuing a fresh approval. Never
reuse another operator's receipt directory or an earlier approval.

## Output and errors

The read command streams bytes, not a formatted text representation. Use
a byte-preserving output redirection or consumer for binary content.
Shell pipelines and terminal rendering may transform or misinterpret
binary data. Do not send sensitive or arbitrary binary content to a terminal.

Success uses the native successful process exit status. Invalid arguments,
inaccessible files and I/O failures use a failure status and diagnostic
messages on standard error. A late failure may leave partial output on
standard output: inspect the exit status rather than treating any output
as a complete successful result.

## Security and troubleshooting

The CLI accesses the explicitly selected path with the process's existing
operating-system permissions. It does not elevate privileges, sandbox
arbitrary code, or make the host environment secure. Run with only the
permissions needed for the task.

- If the executable cannot start, confirm the platform, architecture and
  required native runtime libraries.
- If the read command fails, check the exact path, permissions and file
  availability. Do not elevate privileges merely to suppress a diagnostic.
- If binary output differs from the original, verify that the shell or
  receiving program preserves bytes and check the process exit status.

For confidential vulnerability reporting, follow the
[repository security policy (online)](https://github.com/GProcess/universal-engine/blob/main/SECURITY.md).
Do not disclose sensitive details in public issues.
