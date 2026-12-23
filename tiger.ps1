# SPDX-License-Identifier: GPL-2.0-or-later
<#
.SYNOPSIS
Readiness and contributor checks for Project Tiger.
.DESCRIPTION
Delegates to the existing tools; does not set up, launch, or update the game.
#>
$ErrorActionPreference = 'Stop'
# Native child commands may fail normally; preserve their exit code even if the caller opts in to terminating native errors.
$PSNativeCommandUseErrorActionPreference = $false
$argv = @($args)
function Show-Usage {
    @'
Usage:
  tiger.ps1 doctor [--json]
  tiger.ps1 check [--python | --rust | --scripts] [--title "area: summary"]
  tiger.ps1 test <cli | release | scripts>
  tiger.ps1 knobs [name]
  tiger.ps1 script <world>
  tiger.ps1 log <file>
  tiger.ps1 --help
'@
}
function Fail([string]$Message) {
    [Console]::Error.WriteLine($Message)
    exit 2
}
if ($argv.Count -eq 0 -or $argv[0] -in @('--help', '-h', 'help')) {
    Show-Usage
    exit 0
}
function Find-Python {
    foreach ($name in 'python','python3') {
        foreach ($candidate in @(Get-Command $name -All -CommandType Application -ErrorAction SilentlyContinue)) {
            if (-not $candidate) { continue }
            try {
                $ErrorActionPreference = 'Continue'
                $version = @(& $candidate.Source --version 2>&1)
                if ($LASTEXITCODE -eq 0 -and ($version -match '^Python 3\.\d+')) { return $candidate }
            } catch { continue }
        }
    }
}
$command = $argv[0]
$rest = @()
if ($argv.Count -gt 1) { $rest = @($argv[1..($argv.Count - 1)]) }
$root = $PSScriptRoot
switch ($command) {
    { $_ -in @('test','knobs','script','log') } {
        $driver = Join-Path $root 'tools/tiger_dev.py'
        if (-not (Test-Path -LiteralPath $driver -PathType Leaf)) { Fail 'Contributor tools missing.' }
        $python = Find-Python
        if (-not $python) { Fail 'Python not found; install Python first.' }
        $ErrorActionPreference = 'Continue'
        if ($PSVersionTable.PSEdition -eq 'Desktop') {
            & $python.Source -IB $driver ($command.ToLowerInvariant()) @rest 2>&1 | ForEach-Object { [string]$_ }
        } else { & $python.Source -IB $driver ($command.ToLowerInvariant()) @rest }
        exit $LASTEXITCODE
    }
    'doctor' {
        if ($rest.Count -gt 1 -or ($rest.Count -eq 1 -and $rest[0] -ne '--json')) {
            Fail 'doctor accepts only --json'
        }
        $setup = Join-Path $root 'tools/ps4_setup/d1-tester-setup.ps1'
        if (-not (Test-Path -LiteralPath $setup -PathType Leaf)) { Fail 'Readiness checker missing; use a complete checkout.' }
        # Publish only known status fields, never free-text details, errors or filenames.
        $asJson = $rest.Count -eq 1
        function Show-Status($row) {
            if ($asJson) { $row | ConvertTo-Json -Compress }
            elseif ($row.Contains('servers')) { "servers: " + $row.servers }
            else { "{0}: {1}" -f $row.check, $(if ($row.ok) { 'ok' } else { 'not ready' }) }
        }
        foreach ($tool in 'python','cargo','node','protoc') {
            $found = if ($tool -eq 'python') { Find-Python } else { Get-Command $tool -CommandType Application -ErrorAction SilentlyContinue }
            Show-Status ([ordered]@{check=$tool; ok=[bool]$found})
        }
        try {
            # Setup also writes exception text directly to .NET console writers.
            # These bypass PowerShell stream redirection; restore both even if it throws.
            $outWriter = [Console]::Out
            $errWriter = [Console]::Error
            try {
                [Console]::SetOut([IO.TextWriter]::Null)
                [Console]::SetError([IO.TextWriter]::Null)
                $rows = @(& $setup -Json 2>$null 3>$null 4>$null 5>$null 6>$null)
                $code = $LASTEXITCODE
            } finally {
                [Console]::SetOut($outWriter)
                [Console]::SetError($errWriter)
            }
            foreach ($line in $rows) {
                $row = ConvertFrom-Json -InputObject $line
                if ($row.servers -is [string] -and $row.servers -cin @('hosted','local')) {
                    Show-Status ([ordered]@{servers=$row.servers})
                } elseif ($row.check -is [string] -and $row.check -cin @('game','relay','pwsh','eboot_pin','param_sfo','packages','modules','modules_other','modules_unread','sku_config','manifest','eboot_elf','emulator','emulator_config','servers','network','old_network') -and $row.ok -is [bool]) {
                    Show-Status ([ordered]@{check=$row.check; ok=$row.ok})
                } else { Fail 'Readiness checker returned an unrecognised status.' }
            }
        } catch { Fail 'Readiness checker did not return its status.' }
        exit $code
    }
    'check' {
        $mode = ''
        $title = $null
        for ($i = 0; $i -lt $rest.Count; $i++) {
            switch ($rest[$i]) {
                { $_ -in @('--python', '--rust', '--scripts') } {
                    if ($mode) { Fail 'Select at most one check mode.' }
                    $mode = $_.ToLowerInvariant()
                }
                '--title' {
                    if ($null -ne $title -or $i + 1 -ge $rest.Count) { Fail '--title requires one value.' }
                    $i++
                    $title = $rest[$i]
                    if (-not $title -or $title.StartsWith('--')) { Fail '--title requires one value.' }
                }
                default { Fail "Unknown check argument: $($rest[$i])" }
            }
        }
        if ($null -ne $title -and $mode) { Fail '--title is supported only by the full contributor check.' }
        if ($mode -eq '--scripts') {
            $scriptRoot = Join-Path $root 'tools/script-host'
            if (-not (Test-Path -LiteralPath (Join-Path $scriptRoot 'package.json') -PathType Leaf)) { Fail 'Script host missing; use a complete checkout.' }
            $npmName = if ($IsWindows -or $PSVersionTable.PSEdition -eq 'Desktop') { 'npm.cmd' } else { 'npm' }
            $npm = Get-Command $npmName -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
            if (-not $npm) { Fail 'npm not found; install Node.js first.' }
            Push-Location -LiteralPath $scriptRoot
            try {
                # Windows PowerShell treats redirected native stderr as error records.
                $ErrorActionPreference = 'Continue'
                if ($PSVersionTable.PSEdition -eq 'Desktop') {
                    & $npm.Source test 2>&1 | ForEach-Object { [string]$_ }
                } else { & $npm.Source test }
                $code = $LASTEXITCODE
            } finally { Pop-Location }
            exit $code
        }
        $check = Join-Path $root 'tools/check.py'
        if (-not (Test-Path -LiteralPath $check -PathType Leaf)) { Fail 'Contributor checker missing; use a complete checkout.' }
        $python = Find-Python
        if (-not $python) { Fail 'Python not found; install Python first.' }
        $childArgs = @($check)
        if ($mode) { $childArgs += $mode }
        if ($null -ne $title) { $childArgs += @('--title', $title) }
        Push-Location -LiteralPath $root
        try {
            if (-not $mode) { [Console]::Error.WriteLine('Mission script tests are separate: run tiger.ps1 check --scripts.') }
            $ErrorActionPreference = 'Continue'
            if ($PSVersionTable.PSEdition -eq 'Desktop') {
                & $python.Source @childArgs 2>&1 | ForEach-Object { [string]$_ }
            } else { & $python.Source @childArgs }
            $code = $LASTEXITCODE
        } finally { Pop-Location }
        exit $code
    }
    default { Fail "Unknown command: $command" }
}
