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
