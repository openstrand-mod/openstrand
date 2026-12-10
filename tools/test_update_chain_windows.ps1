# Cross-version release check using the offline updater probe and Setup's install verb.
param(
    [Parameter(Mandatory)][string]$OldSetup,
    [Parameter(Mandatory)][string]$NewSetup,
    [Parameter(Mandatory)][string]$NewVersion,
    [Parameter(Mandatory)][string]$GameExe,
    [string]$Probe
)
$ErrorActionPreference = 'Stop'
if (-not $Probe) { $Probe = Join-Path $PSScriptRoot '..\launcher\build\update-chain-probe.exe' }

function Invoke-Checked($file, [string[]]$arguments, [int]$expected = 0) {
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $file
    $info.Arguments = ($arguments | ForEach-Object { '"' + $_ + '"' }) -join ' '
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $process = [Diagnostics.Process]::Start($info)
    try {
        $output = $process.StandardOutput.ReadToEndAsync()
        $errors = $process.StandardError.ReadToEndAsync()
        if (-not $process.WaitForExit(60000)) {
            $process.Kill()
            $process.WaitForExit()
            throw "Timed out: $file"
        }
        if ($process.ExitCode -ne $expected) {
            throw "$file exited $($process.ExitCode), expected $expected. $($errors.Result) $($output.Result)"
        }
        return "$($output.Result)$($errors.Result)"
    } finally {
        $process.Dispose()
    }
}

function Digest($file) {
    return (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Require($test, [string]$message) {
    if (-not $test) { throw $message }
}

function Assert-Installed($game, $data, $package, $version) {
    $launcher = Join-Path $data 'app\openstrand.exe'
    $status = Invoke-Checked $launcher @('--setup', 'status', '--json', $game, '--data-dir', $data) | ConvertFrom-Json
    Require ($status.state -eq 'up-to-date' -and $status.installed_version -eq $version) "Installed launcher did not report $version as up-to-date."
    $manifest = Get-Content -Raw -LiteralPath (Join-Path $package 'coop-mod.json') | ConvertFrom-Json
    Require ($manifest.version -eq $version -and $manifest.files.Count -gt 0) "Unexpected Setup manifest for $version."
    foreach ($entry in $manifest.files) {
        $base = if ($entry.root -eq 'game') { $game } else { $data }
        $file = Join-Path $base $entry.path
        Require ((Digest $file) -eq $entry.sha256 -and (Get-Item -LiteralPath $file).Length -eq $entry.size) "Wrong installed bytes: $file"
        $receipt = Get-Content -Raw -LiteralPath "$file.coop-receipt.json" | ConvertFrom-Json
        Require ($receipt.version -eq $version -and $receipt.installed -eq $entry.sha256 -and -not $receipt.pending) "Wrong install receipt: $file"
    }
}

Require ($NewVersion -match '^v?[0-9]+\.[0-9]+\.[0-9]+(?:-[0-9A-Za-z.-]+)?$') 'Use a release version or a pre-release with an optional leading v.'
$root = Join-Path $env:TEMP ('OpenStrand update check ' + [guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Path $root | Out-Null
try {
    $game = Join-Path $root 'game'
    $data = Join-Path $root 'data'
    $feed = Join-Path $root 'feed'
    New-Item -ItemType Directory -Path $game, $feed | Out-Null
    Copy-Item -LiteralPath $GameExe -Destination (Join-Path $game 'ds.exe')
    Copy-Item -LiteralPath $OldSetup -Destination (Join-Path $root 'old-setup.exe')
    Copy-Item -LiteralPath $Probe -Destination (Join-Path $root 'probe.exe')
    Copy-Item -LiteralPath $NewSetup -Destination (Join-Path $feed 'OpenStrand-Setup.exe')
    $oldPackage = Join-Path $root 'old'
    $newPackage = Join-Path $root 'new'
    $staged = Join-Path $data "update\OpenStrand-Setup-$NewVersion.exe"

    [void](Invoke-Checked (Join-Path $root 'old-setup.exe') @('/extract', $oldPackage))
    $old = (Get-Content -Raw -LiteralPath (Join-Path $oldPackage 'coop-mod.json') | ConvertFrom-Json).version
    Require ($old -ne $NewVersion) 'Use two different versions.'
    $installArgs = @('--setup', 'install', $game, '--yes', '--data-dir', $data)
    [void](Invoke-Checked (Join-Path $oldPackage 'openstrand.exe') $installArgs)
    Assert-Installed $game $data $oldPackage $old

    $files = @((Join-Path $game 'ds.exe'), (Join-Path $data 'launcher.ini'), (Join-Path $data 'player.key'),
               (Join-Path $data 'playthroughs\fixture\fixture.bin'))
    foreach ($file in $files[1..3]) {
        [void](New-Item -ItemType Directory -Path (Split-Path -Parent $file) -Force)
        [IO.File]::WriteAllBytes($file, [byte[]](1, 3, 7, 255))
    }
    $before = @($files | ForEach-Object { Digest $_ })

    $prefix = 'https://github.com/openstrand-mod/openstrand/releases'
    $assets = @()
    foreach ($name in @('OpenStrand-Setup.exe.sha256', 'OpenStrand-Setup.exe')) {
        $size = if ($name.EndsWith('.sha256')) { (Get-Item -LiteralPath "$NewSetup.sha256").Length }
                else { (Get-Item -LiteralPath $NewSetup).Length }
        $assets += @{name = $name; size = $size; browser_download_url = "$prefix/download/$NewVersion/$name"}
    }
    $release = @{tag_name = $NewVersion; draft = $false; prerelease = $true; html_url = "$prefix/tag/$NewVersion"; assets = $assets}
    ConvertTo-Json -Depth 4 -InputObject @($release) | Set-Content -Encoding ASCII -LiteralPath (Join-Path $feed 'releases.json')
    $checksum = Join-Path $feed 'OpenStrand-Setup.exe.sha256'
    ('0' * 64 + '  OpenStrand-Setup.exe') | Set-Content -Encoding ASCII -LiteralPath $checksum
    $failure = Invoke-Checked (Join-Path $root 'probe.exe') @($data, $feed) 1
    Require ($failure.Contains('SHA-256')) 'The negative check must fail on the checksum.'
    Require (-not (Test-Path -LiteralPath $staged)) 'An unverified Setup was staged.'
    Assert-Installed $game $data $oldPackage $old

    Copy-Item -LiteralPath "$NewSetup.sha256" -Destination $checksum -Force
    Write-Output ((Invoke-Checked (Join-Path $root 'probe.exe') @($data, $feed)).Trim())
    Require ((Digest $staged) -eq (Digest $NewSetup)) 'Staged Setup differs from the candidate asset.'
    [void](Invoke-Checked $staged @('/extract', $newPackage))
    $newLauncher = Join-Path $newPackage 'openstrand.exe'
    $status = Invoke-Checked $newLauncher @('--setup', 'status', '--json', $game, '--data-dir', $data) | ConvertFrom-Json
    Require ($status.state -eq 'update-available' -and $status.installed_version -eq $old) 'Candidate Setup did not recognize the old install.'
    [void](Invoke-Checked $newLauncher $installArgs)
    Assert-Installed $game $data $newPackage $NewVersion
    for ($i = 0; $i -lt $files.Count; $i++) {
        Require ((Digest $files[$i]) -eq $before[$i]) "Upgrade changed preserved data: $($files[$i])"
    }
    Write-Output "PASS: $old -> $NewVersion, bad checksum rejected, installed hashes and receipts match, executable and co-op data preserved."
} finally {
    Remove-Item -LiteralPath $root -Recurse -Force
}
