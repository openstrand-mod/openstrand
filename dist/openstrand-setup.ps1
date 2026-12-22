# OpenStrand Setup without a window: the verbs every co-op Setup takes (co-op mod standard J9).
# OpenStrand-Setup.exe passes them on unchanged; the files are the launcher's job (openstrand.exe --setup,
# launcher/install.cpp), this script adds what uninstall must also take away (shortcut, invite links, firewall rules).
#   OpenStrand-Setup.exe status [--json] [<game folder>]   without a folder: every install found in the Steam libraries
#   OpenStrand-Setup.exe install <game folder> --yes
#   OpenStrand-Setup.exe uninstall <game folder> --yes
#   exit codes: 0 done, 1 failed, 2 usage, 3 unsupported game build, 4 the game is running
# Install from here sets no options (shortcut, firewall, invite links): those are the window's ticks. Over an install made
# under the project's earlier name it moves that install's shortcut and invite links to the new name.
# `firewall add|remove <game folder>` is the window's elevated step (one administrator prompt); it is not a public verb.
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'install-state.ps1')
$words = @($args | ForEach-Object { "$_" })
$verb = if ($words.Count) { $words[0] } else { '' }
$usage = 'Use: status [--json] [<game folder>] | install <game folder> --yes | uninstall <game folder> --yes'
function Out-Result($result) {
    if ($result.Output) { [Console]::Out.Write($result.Output) }
    if ($result.Error) { [Console]::Error.Write($result.Error) }
}
try {
    switch ($verb) {
        'status' {
            $result = Invoke-DsSetup $words      # the same words, verb first
            Out-Result $result
            exit $result.ExitCode
        }
        'install' {
            $result = Invoke-DsSetup $words      # the same words, verb first
            Out-Result $result
            if ($result.ExitCode -eq 0) { try { Move-DsLegacyOptions } catch { [Console]::Error.WriteLine("$($_.Exception.Message)") } }
            exit $result.ExitCode
        }
        'uninstall' {
            $result = Invoke-DsSetup $words      # the same words, verb first
            Out-Result $result
            if ($result.ExitCode -eq $script:DsExitUsage -or $result.ExitCode -eq $script:DsExitRunning) { exit $result.ExitCode }
            $code = $result.ExitCode
            Remove-DsUserOptions
            $game = @($words | Select-Object -Skip 1 | Where-Object { $_ -notlike '--*' })[0]
            if ($game -and @(Get-DsFirewallRules $game).Count) {
                try { Set-DsFirewallNow $game $true }
                catch {
                    [Console]::Error.WriteLine('The Windows Firewall rules for OpenStrand are still there: removing them needs administrator permission. Run Setup and choose Uninstall, or run this from an administrator prompt.')
                    $code = $script:DsExitFailed
                }
            }
            exit $code
        }
        'options' {   # the Setup window's three choices (launcher/setup_window.h); not a public verb
            if ($words.Count -lt 2) { [Console]::Error.WriteLine($usage); exit $script:DsExitUsage }
            $game = $words[1]
            if ($words.Count -eq 2) { [Console]::Out.Write((Get-DsOptions $game | ConvertTo-Json -Compress)); exit 0 }
            $on = @{}
            foreach ($word in $words[2..($words.Count - 1)]) {
                if ($word -notmatch '^(shortcut|invites|firewall)=(on|off)$') { [Console]::Error.WriteLine($usage); exit $script:DsExitUsage }
                $on[$Matches[1]] = $Matches[2] -eq 'on'
            }
            Set-DsUserOptions ([bool]$on['shortcut']) ([bool]$on['invites'])
            Set-DsFirewallWish $game ([bool]$on['firewall'])
            exit 0
        }
        'firewall' {
            if ($words.Count -ne 3 -or $words[1] -notin 'add', 'remove') { [Console]::Error.WriteLine($usage); exit $script:DsExitUsage }
            Set-DsFirewallNow $words[2] ($words[1] -eq 'remove')
            exit 0
        }
        default { [Console]::Error.WriteLine($usage); exit $script:DsExitUsage }
    }
} catch {
    [Console]::Error.WriteLine("$($_.Exception.Message)")
    exit $script:DsExitFailed
}
