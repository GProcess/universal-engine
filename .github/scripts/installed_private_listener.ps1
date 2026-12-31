# Read-only installed peer preflight. Never create or alter a network rule.
param(
    [Parameter(Mandatory = $true)][string]$HostAddress,
    [Parameter(Mandatory = $true)][ValidateRange(1, 32)][int]$PrefixLength,
    [Parameter(Mandatory = $true)][ValidateRange(1024, 65535)][int]$ListenerPort,
    [Parameter(Mandatory = $true)][ValidatePattern('^ue118-[0-9a-f]{32}$')][string]$RuleName,
    [Parameter(Mandatory = $true)][ValidateRange(1, 2147483647)][int]$PeerProcessId
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$WarningPreference = 'SilentlyContinue'

function Observe-PrivateListener {
    try {
        $ip = @(Get-NetIPAddress -AddressFamily IPv4 |
            Where-Object IPAddress -eq $HostAddress)
    } catch { return 'interface-query-failed' }
    if ($ip.Count -ne 1) { return 'interface-count' }
    if ($ip[0].PrefixLength -ne $PrefixLength) { return 'interface-prefix' }
    if ($ip[0].InterfaceAlias -notlike 'vEthernet (WSL*') { return 'interface-kind' }

    try {
        $existing = @(Get-NetFirewallRule | Where-Object Name -eq $RuleName)
    } catch { return 'firewall-query-failed' }
    if ($existing.Count -ne 0) { return 'rule-conflict' }

    for ($i = 0; $i -lt 3; $i++) {
        try {
            $listener = @(Get-NetTCPConnection -State Listen |
                Where-Object OwningProcess -eq $PeerProcessId)
        } catch { return 'listener-query-failed' }
        if ($listener.Count -ne 0) { break }
        if ($i -lt 2) { Start-Sleep -Milliseconds 150 }
    }
    if ($listener.Count -ne 1) { return 'listener-count' }
    if ($listener[0].LocalAddress -ne $HostAddress) { return 'listener-address' }
    if ($listener[0].LocalPort -ne $ListenerPort) { return 'listener-port' }
    return 'ok'
}

try {
    if ($env:GITHUB_ACTIONS -ne 'true' -or
        $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or
        $env:GITHUB_REPOSITORY -ne 'GProcess/universal-engine') {
        Write-Output 'outside-hosted-scope'
        exit 0
    }
    $address = [System.Net.IPAddress]::Parse($HostAddress)
    if ($address.AddressFamily -ne [System.Net.Sockets.AddressFamily]::InterNetwork -or
        $address.ToString() -cne $HostAddress) {
        Write-Output 'invalid-address'
        exit 0
    }
    Write-Output (Observe-PrivateListener)
    exit 0
} catch {
    # Never emit provider details, paths, addresses or raw exception messages.
    Write-Output 'observation-exception'
    exit 0
}
