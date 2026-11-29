param(
    [switch]$SkipTests,
    [string]$Output = "dist"
)

$ErrorActionPreference = "Stop"
Set-Location (Split-Path -Parent $PSScriptRoot)

function Invoke-Checked {
    param([string]$Description, [scriptblock]$Command)
    Write-Host "==> $Description"
    & $Command
    if ($LASTEXITCODE -ne 0) {
        throw "$Description failed (exit code $LASTEXITCODE)"
    }
}

$version = "1.0.0"
$target = Join-Path $Output "AndroidDeviceLab-$version-portable"
$zip = "$target.zip"

Invoke-Checked "Configure (portable preset)" { cmake --preset portable }
Invoke-Checked "Build (Release)" { cmake --build --preset portable-release }
if (-not $SkipTests) {
    Invoke-Checked "Run tests (Release)" { ctest --preset portable-release }
}

if (Test-Path $target) { Remove-Item $target -Recurse -Force }
if (Test-Path $zip) { Remove-Item $zip -Force }
Invoke-Checked "Install to $target" { cmake --install build/portable --config Release --prefix $target }

Compress-Archive -Path (Join-Path $target "*") -DestinationPath $zip
Write-Host "Portable package: $zip"