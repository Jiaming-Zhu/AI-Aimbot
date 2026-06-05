param(
    [Parameter(Mandatory = $true)]
    [string]$PanelExe,

    [Parameter(Mandatory = $true)]
    [string]$RuntimeExe,

    [string]$ResourceName = "AimbotControlPanel.Resources.AI_Aimbot_CPP.exe"
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path -LiteralPath $PanelExe)) {
    throw "Panel exe not found: $PanelExe"
}
if (-not (Test-Path -LiteralPath $RuntimeExe)) {
    throw "Runtime exe not found: $RuntimeExe"
}

$runtimeHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $RuntimeExe).Hash.ToUpperInvariant()
$assemblyPath = (Resolve-Path -LiteralPath $PanelExe).Path
$assembly = [Reflection.Assembly]::LoadFile($assemblyPath)
$stream = $assembly.GetManifestResourceStream($ResourceName)
if ($null -eq $stream) {
    throw "Embedded runtime resource not found: $ResourceName"
}

try {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $resourceHash = [BitConverter]::ToString($sha.ComputeHash($stream)).Replace("-", "").ToUpperInvariant()
    } finally {
        $sha.Dispose()
    }
} finally {
    $stream.Dispose()
}

if ($runtimeHash -ne $resourceHash) {
    Write-Host "Runtime exe hash:   $runtimeHash"
    Write-Host "Embedded res hash:  $resourceHash"
    throw "Embedded runtime hash does not match runtime exe."
}

Write-Host "[OK] Embedded runtime hash matches: $($runtimeHash.Substring(0, 12))"
