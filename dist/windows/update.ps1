# Installs the release named in update.txt, which the menu writes when the player says yes; play.bat runs it and starts
# the game again. Only the package's own files are replaced; the old ones stay in previous\.
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'  # its bar makes the download many times slower
Set-Location -LiteralPath $PSScriptRoot
try {
    $version = (Get-Content update.txt -TotalCount 1).Trim()
    Remove-Item update.txt
    if ($version -notmatch '^v\d+\.\d+\.\d+$') { throw 'no version' }
    $name = "OpenBF1942-Plus-$version-windows-x64"
    $site = 'OpenGamePlus/OpenBF1942-Plus/releases'
    Write-Host "Downloading OpenBF1942-Plus $version"
    if (Test-Path update.tmp) { Remove-Item update.tmp -Recurse -Force }
    New-Item update.tmp -ItemType Directory | Out-Null
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    # The SHA-256 that GitHub states for the package
    $release = Invoke-RestMethod "https://api.github.com/repos/$site/tags/$version" -TimeoutSec 30
    $digest = ($release.assets | Where-Object { $_.name -eq "$name.zip" }).digest
    if ($digest -notmatch '^sha256:[0-9a-f]{64}$') { throw 'GitHub does not tell of the package' }
    Invoke-WebRequest "https://github.com/$site/download/$version/$name.zip" -OutFile update.tmp\package.zip -UseBasicParsing
    if ("sha256:$((Get-FileHash update.tmp\package.zip -Algorithm SHA256).Hash)" -ne $digest) { throw 'the download is damaged' }
    Expand-Archive update.tmp\package.zip update.tmp
    $new = "update.tmp\$name"
    if (-not ((Test-Path "$new\obf_mapview.exe") -and (Test-Path "$new\play.bat"))) { throw 'the package cannot be read' }
    if (Test-Path previous) { Remove-Item previous -Recurse -Force }
    New-Item previous -ItemType Directory | Out-Null
    try {
        foreach ($f in (Get-ChildItem $new).Name) {
            if (Test-Path $f) { Move-Item $f previous }
            Move-Item "$new\$f" .
        }
    } catch {
        foreach ($f in (Get-ChildItem previous).Name) {
            if (Test-Path $f) { Remove-Item $f -Recurse -Force }
            Move-Item "previous\$f" .
        }
        throw
    }
    Write-Host "Updated to $version. The version before is in the folder previous."
} catch {
    Write-Host "Not updated: $($_.Exception.Message)"
    Read-Host 'Enter starts the version you have'
}
if (Test-Path update.tmp) { Remove-Item update.tmp -Recurse -Force -ErrorAction SilentlyContinue }
