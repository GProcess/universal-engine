# Disposable hosted machine only. Never change Program Files permissions.
param([Parameter(Mandatory)][string]$Data, [Parameter(Mandatory)][string]$Probe)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or
    $env:UE_QUALIFY_REMOTE -ne 'ON' -or !$IsWindows -or ![Environment]::Is64BitProcess) {
    throw 'Isolated Windows distribution job required'
}

$base = [Environment]::GetFolderPath([Environment+SpecialFolder]::ProgramFiles)
if (!$base -or (Get-Item -LiteralPath $base).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)) {
    throw 'Unsupported Program Files directory'
}
$root = Join-Path $base 'UniversalEngineCapacity'
$bundle = Join-Path $Data 'capacity'
$image = 'universal-engine-capacity-host.exe'
$native = 'ue_capacity_native.dll'
$external = 'ue_capacity_external.exe'
$receipt = Join-Path $root 'receipt\capacity-receipt.txt'
$manifest = Join-Path $root 'deployment.approval'
$session = [guid]::NewGuid().ToString('N').Substring(0, 12)
$stdout = Join-Path $env:RUNNER_TEMP "$session.out"
$stderr = Join-Path $env:RUNNER_TEMP "$session.err"
$operatorAccount = $null
$secret = ConvertTo-SecureString ('UE!9a' + [guid]::NewGuid().ToString('N')) -AsPlainText -Force

function Set-TestProtection([string]$Path, [string]$Rights) {
    $acl = Get-Acl -LiteralPath $Path
    $acl.SetSecurityDescriptorSddlForm("O:BAD:P(A;OICI;FA;;;BA)(A;OICI;FA;;;SY)$Rights")
    Set-Acl -LiteralPath $Path -AclObject $acl
}

function Get-TestDigest([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Set-TestApproval([string]$Principal, [string]$Setting) {
    $lines = @(
        'schema=2'
        "revision=$env:GITHUB_SHA"
        "host_sha256=$(Get-TestDigest (Join-Path $bundle $image))"
        "native_sha256=$(Get-TestDigest (Join-Path $bundle $native))"
        "external_sha256=$(Get-TestDigest (Join-Path $bundle $external))"
        "operator=$Principal"
        'approval=hosted-test'
        "receipt=$Setting"
    )
    [IO.File]::WriteAllText($manifest, ($lines -join [char]10) + [char]10, [Text.Encoding]::ASCII)
    Set-TestProtection $manifest "(A;;FR;;;$sid)"
}

function Invoke-InstalledCommand([string]$Command, [int]$Expected = 0, [string]$Program = $image) {
    $options = @{
        FilePath = Join-Path $root $Program
        ArgumentList = $Command
        WorkingDirectory = $root
        Credential = $credential
        RedirectStandardOutput = $stdout
        RedirectStandardError = $stderr
        PassThru = $true
        Wait = $true
    }
    $process = Start-Process @options
    if ($process.ExitCode -ne $Expected -or (Get-Item -LiteralPath $stderr).Length) {
        throw "Unexpected installed status for $($Command.Split(' ')[0])"
    }
    [IO.File]::ReadAllText($stdout).TrimEnd()
}

function Assert-Refused {
    if ((Invoke-InstalledCommand 'list') -ne 'No declared profiles.') {
        throw 'Unexpected profile admission'
    }
}

function Assert-NoReceipt {
    $outcome = Invoke-InstalledCommand $writeCommand 1 | ConvertFrom-Json
    if ($outcome.ok -or $outcome.effects_entered -ne 0 -or $null -ne $outcome.outputs -or
        (Test-Path -LiteralPath $receipt)) { throw 'Receipt denial failed' }
}

# Exclusive creation is outside the cleanup block. An existing installation
# must never be reused, modified or removed by a test.
New-Item -ItemType Directory -Path $root | Out-Null
try {
    $operatorAccount = New-LocalUser -Name "ue$session" -Password $secret
    $sid = $operatorAccount.SID.Value
    $users = Get-LocalGroup -SID 'S-1-5-32-545'
    if ($sid -notin (Get-LocalGroupMember -Group $users).SID.Value) {
        Add-LocalGroupMember -Group $users -Member $operatorAccount
    }
    $credential = [pscredential]::new("$env:COMPUTERNAME\$($operatorAccount.Name)", $secret)
    Set-TestProtection $root "(A;OICI;FRFX;;;$sid)"
    foreach ($name in @($image, $native, $external)) {
        $path = Join-Path $root $name
        Copy-Item -LiteralPath (Join-Path $bundle $name) -Destination $path
        Set-TestProtection $path "(A;;FRFX;;;$sid)"
        if ((Get-TestDigest $path) -ne (Get-TestDigest (Join-Path $bundle $name))) {
            throw 'Unexpected installed bytes'
        }
    }
    foreach ($sample in @('capacity-plan', 'capacity-request', 'receipt-plan', 'receipt-request', 'block-count')) {
        Copy-Item -LiteralPath (Join-Path $Data "examples\host\$sample.json") -Destination $root
    }
    $writeCommand = 'compose --profile ue.capacity --plan receipt-plan.json --request receipt-request.json --outcome-schema 2'
    Assert-Refused
    Set-TestApproval 'S-1-5-18' 'off'
    Assert-Refused
    Set-TestApproval $sid 'off'
    if (!(Invoke-InstalledCommand 'list').StartsWith('Declared profile: ue.capacity')) {
        throw 'Protected Windows deployment refused'
    }
    $call = Invoke-InstalledCommand 'invoke --profile ue.capacity --request block-count.json --outcome-schema 2' | ConvertFrom-Json
    if (!$call.ok -or $call.outputs.output.value -ne '2' -or $call.cleanup -ne 'complete') {
        throw 'Installed invocation failed'
    }
    $mixed = Invoke-InstalledCommand 'compose --profile ue.capacity --plan capacity-plan.json --request capacity-request.json --outcome-schema 2' | ConvertFrom-Json
    if (!$mixed.ok -or $mixed.outputs.output.value -ne '8192' -or $mixed.cleanup -ne 'complete' -or
        $mixed.external.confirmed_success -ne 1 -or $mixed.external_cleanup_unconfirmed) {
        throw 'Installed composition failed'
    }
    $bin = Join-Path $Data '..\..\bin'
    Copy-Item -LiteralPath $Probe -Destination $root
    foreach ($program in @('universal-engine.exe', 'universal-engine-host.exe')) {
        Copy-Item -LiteralPath (Join-Path $bin $program) -Destination $root
    }
    $arguments = "universal-engine.exe universal-engine-host.exe $image"
    $measurements = Invoke-InstalledCommand $arguments 0 'ue_installed_probe.exe'
    if (($measurements -split '\r?\n').Count -ne 80) { throw 'Incomplete process measurements' }
    Write-Output $measurements
    Set-TestApproval $sid 'on'
    Assert-NoReceipt
    $directory = New-Item -ItemType Directory -Path (Join-Path $root 'receipt')
    Set-TestProtection $directory.FullName "(A;;0x1200ab;;;$sid)(A;OIIO;FRFW;;;$sid)"
    Set-TestApproval $sid 'off'
    Assert-NoReceipt
    Set-TestApproval $sid 'on'
    $result = Invoke-InstalledCommand $writeCommand | ConvertFrom-Json
    if (!$result.ok -or $result.effects_completed -ne 1 -or $result.external.confirmed_success -ne 2 -or
        $result.cleanup -ne 'complete' -or [IO.File]::ReadAllText($receipt) -cne ("capacity_bytes=8192" + [char]10)) {
        throw 'Installed receipt failed'
    }
    $stamp = (Get-Item -LiteralPath $receipt).LastWriteTimeUtc
    Invoke-InstalledCommand $writeCommand 1 | Out-Null
    if ((Get-Item -LiteralPath $receipt).LastWriteTimeUtc -ne $stamp -or
        [IO.File]::ReadAllText($receipt) -cne ("capacity_bytes=8192" + [char]10)) {
        throw 'Existing receipt changed'
    }
    Set-TestProtection $manifest "(A;;FRFW;;;$sid)"
    Assert-Refused
    Set-TestApproval $sid 'off'
    $linked = Join-Path $root 'original.dll'
    $module = Join-Path $root $native
    Move-Item -LiteralPath $module -Destination $linked
    New-Item -ItemType SymbolicLink -Path $module -Target $linked | Out-Null
    Assert-Refused
    Remove-Item -LiteralPath $module
    Move-Item -LiteralPath $linked -Destination $module
    if (!(Invoke-InstalledCommand 'list').StartsWith('Declared profile: ue.capacity')) {
        throw 'Restored Windows producer refused'
    }
    New-Item -ItemType HardLink -Path (Join-Path $root 'alias') -Target (Join-Path $root $native) | Out-Null
    Assert-Refused
    Write-Output 'Installed Windows operator, composition, receipt and file protection checks passed'
}
finally {
    try {
        Remove-Item -LiteralPath $root -Recurse -Force
        Remove-Item -LiteralPath $stdout,$stderr -Force -ErrorAction SilentlyContinue
    }
    finally {
        if ($operatorAccount) { Remove-LocalUser -SID $operatorAccount.SID }
        $secret.Dispose()
    }
}
