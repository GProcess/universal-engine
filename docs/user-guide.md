# User Guide — Standalone CLI

Universal Engine Runtime is a small standalone command-line application.
It is not a service, daemon or universal application launcher. The SDK
is a separate profile for embedding the engine's mechanisms in a compatible
application.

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
