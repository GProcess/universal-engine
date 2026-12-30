param([Parameter(Mandatory = $true)][string]$Binary)
$ErrorActionPreference = 'Stop'
# SCM failure controls have expected native nonzero exit codes.
$PSNativeCommandUseErrorActionPreference = $false
$PSNativeCommandArgumentPassing = 'Standard'

function Require([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
}

Require ($IsWindows -and $env:RUNNER_ENVIRONMENT -eq 'github-hosted' -and
    $env:GITHUB_REPOSITORY -eq 'GProcess/universal-engine') 'Outside authorized hosted runner'
$principal = [Security.Principal.WindowsPrincipal]::new(
    [Security.Principal.WindowsIdentity]::GetCurrent())
Require ($principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) 'No SCM setup rights'
$revision = (git rev-parse HEAD).Trim()
Require ($LASTEXITCODE -eq 0 -and $revision -eq $env:GITHUB_SHA) 'Unexpected checkout'
$binaryPath = (Resolve-Path -LiteralPath $Binary).Path
$digest = (Get-FileHash -LiteralPath $binaryPath -Algorithm SHA256).Hash.ToLowerInvariant()
$name = 'UniversalEngine'
$account = 'NT SERVICE\UniversalEngine'
$sc = Join-Path $env:SystemRoot 'System32\sc.exe'
$acl = Join-Path $env:SystemRoot 'System32\icacls.exe'

# A virtual service account requires a null password POINTER, not a pointer
# to an empty string. Invoke the documented SCM API directly for creation;
# sc.exe remains the independent observer and control client.
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class UeTask113Scm {
    [DllImport("advapi32.dll", EntryPoint = "OpenSCManagerW",
        CharSet = CharSet.Unicode, ExactSpelling = true, SetLastError = true)]
    public static extern IntPtr OpenManager(IntPtr machine, IntPtr database,
        uint access);
    [DllImport("advapi32.dll", EntryPoint = "CreateServiceW",
        CharSet = CharSet.Unicode, ExactSpelling = true, SetLastError = true)]
    public static extern IntPtr Create(IntPtr manager, string name, string display,
        uint access, uint type, uint start, uint error, string binary,
        IntPtr group, IntPtr tag, IntPtr dependencies, string account, IntPtr password);
    [DllImport("advapi32.dll", EntryPoint = "CloseServiceHandle",
        ExactSpelling = true, SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool Close(IntPtr handle);
}
'@

function Invoke-Sc([string[]]$Arguments, [int[]]$Allowed = @(0)) {
    $output = & $sc @Arguments 2>&1
    $code = $LASTEXITCODE
    foreach ($line in $output) { Write-Host $line }
    Require ($code -in $Allowed) ("Unexpected SCM command exit: " + $code)
    return $code
}

function Service-State {
    Get-CimInstance -ClassName Win32_Service -Filter "Name='UniversalEngine'"
}

function Wait-State([string]$State, [bool]$Failure = $false) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        $current = Service-State
        Require ($null -ne $current) 'Missing actual SCM registration'
        if ($Failure -and $current.State -eq 'Running') {
            throw 'Negative trial published observed running state'
        }
        if ($current.State -eq $State -and
            ($State -ne 'Stopped' -or $current.ProcessId -eq 0) -and
            (-not $Failure -or ($current.ExitCode -eq 1066 -and
                               $current.ServiceSpecificExitCode -eq 1))) {
            return $current
        }
        Start-Sleep -Milliseconds 100
    } while ($timer.Elapsed.TotalSeconds -lt 15)
    throw ("SCM state not confirmed: " + $State)
}

function Wait-Gone($Identity) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        $process = Get-Process -Id $Identity.Id -ErrorAction SilentlyContinue
        if ($null -eq $process -or $process.StartTime.ToUniversalTime().Ticks -ne $Identity.Start) {
            return
        }
        Start-Sleep -Milliseconds 100
    } while ($timer.Elapsed.TotalSeconds -lt 8)
    throw 'Test service process still exists'
}

function Observe {
    $service = Wait-State 'Running'
    Require ($service.ProcessId -gt 0 -and $service.StartName -eq $account -and
        $service.StartMode -eq 'Manual') 'Unexpected SCM runtime configuration'
    $processId = $service.ProcessId
    $native = Get-CimInstance -ClassName Win32_Process -Filter "ProcessId=$processId"
    Require ($null -ne $native -and $native.ExecutablePath -eq $staged) 'Unexpected service image'
    $owner = Invoke-CimMethod -InputObject $native -MethodName GetOwnerSid
    Require ($owner.ReturnValue -eq 0 -and $owner.Sid -eq $serviceSid) 'Actual process SID mismatch'
    $process = Get-Process -Id $processId
    $identity = [pscustomobject]@{
        Id = $process.Id
        Start = $process.StartTime.ToUniversalTime().Ticks
    }
    Write-Host ([ordered]@{
        manager = 'SCM'; state = 'running'; process_id = $identity.Id
        start_ticks = $identity.Start; dedicated_service_sid = $true
        handles = $process.HandleCount; threads = $process.Threads.Count
        working_set_bytes = $process.WorkingSet64
        private_bytes = $process.PrivateMemorySize64
        cpu_ms = $process.TotalProcessorTime.TotalMilliseconds
    } | ConvertTo-Json -Compress)
    return $identity
}

function Confirm-Stopped($Identity) {
    $stopped = Wait-State 'Stopped'
    Require ($stopped.ExitCode -eq 0 -and $stopped.ServiceSpecificExitCode -eq 0 -and
        $stopped.ProcessId -eq 0) 'Unconfirmed clean service stop'
    Wait-Gone $Identity
}

function Reject-Start {
    [void](Invoke-Sc @('start', $name) @(0, 1066, 1067))
    $failed = Wait-State 'Stopped' $true
    Require ($failed.ProcessId -eq 0) 'Residual process after refused start'
    Write-Host 'SCM: startup refused; service-specific exit=1; no remaining service PID'
}

Require ($null -eq (Service-State)) 'Conflicting service; refusing to overwrite'
[void](Invoke-Sc @('query', $name) @(1060))
$root = Join-Path $env:ProgramData ('ue-task113-' + [Guid]::NewGuid().ToString('N'))
$created = $false
$ownedDirectory = $false
$identities = [System.Collections.Generic.List[object]]::new()
try {
    [void](New-Item -ItemType Directory -Path $root)
    $ownedDirectory = $true
    & $acl $root '/inheritance:r' '/grant:r' '*S-1-5-18:(OI)(CI)F' '*S-1-5-32-544:(OI)(CI)F'
    Require ($LASTEXITCODE -eq 0) 'Unable to protect test directory'
    $staged = Join-Path $root 'host.exe'
    Copy-Item -LiteralPath $binaryPath -Destination $staged
    Require ((Get-FileHash -LiteralPath $staged -Algorithm SHA256).Hash.ToLowerInvariant() -eq
        $digest) 'Staged host digest mismatch'
    $valid = Join-Path $root 'valid.json'
    $invalid = Join-Path $root 'invalid.json'
    Set-Content -LiteralPath $valid -Value '{"schema":1}' -Encoding utf8NoBOM -NoNewline
    Set-Content -LiteralPath $invalid -Value '{"schema":1,"unknown":true}' -Encoding utf8NoBOM -NoNewline
    $command = '"{0}" service --config "{1}"' -f $staged, $valid
    $zero = [IntPtr]::Zero
    # SC_MANAGER_CREATE_SERVICE, SERVICE_QUERY_STATUS, SERVICE_WIN32_OWN_PROCESS,
    # SERVICE_DEMAND_START, SERVICE_ERROR_NORMAL. No password buffer is supplied.
    $manager = [UeTask113Scm]::OpenManager($zero, $zero, 2)
    if ($manager -eq $zero) {
        throw [ComponentModel.Win32Exception]::new(
            [Runtime.InteropServices.Marshal]::GetLastWin32Error())
    }
    try {
        $serviceHandle = [UeTask113Scm]::Create($manager, $name, $name, 4, 16, 3, 1,
            $command, $zero, $zero, $zero, $account, $zero)
        if ($serviceHandle -eq $zero) {
            throw [ComponentModel.Win32Exception]::new(
                [Runtime.InteropServices.Marshal]::GetLastWin32Error())
        }
        $created = $true
        Require ([UeTask113Scm]::Close($serviceHandle)) 'Cannot close created service handle'
    } finally {
        Require ([UeTask113Scm]::Close($manager)) 'Cannot close SCM manager handle'
    }
    Write-Host 'SCM: native virtual account registration created with null password pointer'
    $serviceSid = ([Security.Principal.NTAccount]::new($account)).Translate(
        [Security.Principal.SecurityIdentifier]).Value
    & $acl $root '/grant:r' ("*" + $serviceSid + ':(OI)(CI)RX') '*S-1-5-19:(OI)(CI)RX'
    Require ($LASTEXITCODE -eq 0) 'Unable to grant restricted fixture access'
    [void](Invoke-Sc @('privs', $name, 'SeChangeNotifyPrivilege'))
    $privileges = & $sc qprivs $name
    Require ($LASTEXITCODE -eq 0) 'Cannot inspect required service privileges'
    $observed = @([regex]::Matches(($privileges -join [Environment]::NewLine), 'Se[A-Za-z]+Privilege') |
        ForEach-Object { $_.Value })
    Require ($observed.Count -eq 1 -and $observed[0] -eq 'SeChangeNotifyPrivilege') 'Unexpected privileges'
    $registration = Service-State
    Require ($registration.PathName -eq $command -and $registration.StartName -eq $account -and
        $registration.StartMode -eq 'Manual') 'Unexpected service registration'
    Write-Host "SCM qualification: revision=$revision host_sha256=$digest; demand start; restricted privileges"

    [void](Invoke-Sc @('start', $name))
    $first = Observe
    $identities.Add($first)
    Start-Sleep -Seconds 1
    $idle = Observe
    Require ($idle.Id -eq $first.Id -and $idle.Start -eq $first.Start) 'Idle process changed'
    [void](Invoke-Sc @('stop', $name))
    Confirm-Stopped $first
    [void](Invoke-Sc @('start', $name))
    $second = Observe
    $identities.Add($second)
    Require ($first.Id -ne $second.Id -or $first.Start -ne $second.Start) 'Restart reused process'
    [void](Invoke-Sc @('stop', $name))
    Confirm-Stopped $second
    Write-Host 'SCM: fresh restart and cooperative stop confirmed'

    $badCommand = '"{0}" service --config "{1}"' -f $staged, $invalid
    [void](Invoke-Sc @('config', $name, 'binPath=', $badCommand))
    Require ((Service-State).PathName -eq $badCommand) 'Invalid configuration not selected'
    Reject-Start
    # Successful start/stop resets prior service-specific failure status.
    [void](Invoke-Sc @('config', $name, 'binPath=', $command))
    [void](Invoke-Sc @('start', $name))
    $third = Observe
    $identities.Add($third)
    [void](Invoke-Sc @('stop', $name))
    Confirm-Stopped $third
    [void](Invoke-Sc @('config', $name, 'obj=', 'NT AUTHORITY\LocalService', 'password=', ''))
    Require ((Service-State).StartName -eq 'NT AUTHORITY\LocalService') 'Wrong identity not selected'
    Reject-Start
} finally {
    $failures = [System.Collections.Generic.List[string]]::new()
    if ($created) {
        try {
            $state = Service-State
            if ($null -ne $state -and $state.State -ne 'Stopped') {
                [void](Invoke-Sc @('stop', $name) @(0, 1062))
                [void](Wait-State 'Stopped')
            }
        } catch { $failures.Add($_.Exception.Message) }
        try {
            [void](Invoke-Sc @('delete', $name))
            $timer = [Diagnostics.Stopwatch]::StartNew()
            while ($null -ne (Service-State) -and $timer.Elapsed.TotalSeconds -lt 10) {
                Start-Sleep -Milliseconds 100
            }
            Require ($null -eq (Service-State)) 'Residual SCM registration'
            [void](Invoke-Sc @('query', $name) @(1060))
        } catch { $failures.Add($_.Exception.Message) }
    }
    foreach ($identity in $identities) {
        try { Wait-Gone $identity } catch { $failures.Add($_.Exception.Message) }
    }
    if ($ownedDirectory) {
        try {
            if ($created) {
                $timer = [Diagnostics.Stopwatch]::StartNew()
                do {
                    $residual = @(Get-CimInstance -ClassName Win32_Process -Filter "Name='host.exe'" |
                        Where-Object { $_.ExecutablePath -eq $staged })
                    if ($residual.Count -eq 0) { break }
                    Start-Sleep -Milliseconds 100
                } while ($timer.Elapsed.TotalSeconds -lt 8)
                Require ($residual.Count -eq 0) 'Residual process using staged image'
                Require ($null -eq (Service-State)) 'Service remains registered'
            }
            Remove-Item -LiteralPath $root -Recurse -Force
            Require (-not (Test-Path -LiteralPath $root)) 'Residual staging directory'
        } catch { $failures.Add($_.Exception.Message) }
    }
    Require ($failures.Count -eq 0) ("Incomplete cleanup: " + ($failures -join '; '))
    Write-Host 'SCM: test-owned registration, processes and files removed'
}
# Every native command has been checked against its exact allowed status.
# The final absence control intentionally leaves a nonzero native exit code.
# Only reach this success return after the trial AND its cleanup passed.
Write-Host 'SV-113 Windows real-manager qualification passed'
exit 0
