# SPDX-License-Identifier: BSD-3-Clause
# Copyright Contributors to the OpenColorIO Project.

# Download and extract the latest Doxygen Windows x64 zip into the given folder.
# Uses only built-in PowerShell features (no chocolatey, jq or unzip needed).

param(
    [Parameter(Mandatory=$true)][string]$DoxygenLocation
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

function Invoke-WithRetry([scriptblock]$Action, [int]$Attempts = 5) {
    for ($i = 1; $i -le $Attempts; $i++) {
        try { return & $Action }
        catch {
            if ($i -eq $Attempts) { throw }
            Write-Host "Attempt $i failed: $($_.Exception.Message). Retrying..."
            Start-Sleep -Seconds (5 * $i)
        }
    }
}

$release = Invoke-WithRetry {
    Invoke-RestMethod -Headers @{ 'User-Agent' = 'ocio-ci' } -Uri 'https://api.github.com/repos/doxygen/doxygen/releases/latest'
}
$asset = $release.assets | Where-Object { $_.name -match 'doxygen-.*\.x64\.bin\.zip' } | Select-Object -First 1
if (-not $asset) { throw 'Could not find the Doxygen x64 zip in the latest release.' }
$url = $asset.browser_download_url
Write-Host "Downloading $url"

New-Item -ItemType Directory -Force -Path $DoxygenLocation | Out-Null
$zip = Join-Path $DoxygenLocation 'doxygen.zip'
Invoke-WithRetry { Invoke-WebRequest -Uri $url -OutFile $zip }
Expand-Archive -Path $zip -DestinationPath $DoxygenLocation -Force
