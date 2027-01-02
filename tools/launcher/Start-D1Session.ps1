# SPDX-FileCopyrightText: Copyright 2026 xpbeats00-sudo (Platinum Banner)
# SPDX-License-Identifier: GPL-2.0-or-later
<#
.SYNOPSIS
  What Destiny.exe runs for one session: the repository's own lab scripts, with the settings the
  Settings window wrote.
.DESCRIPTION
  Adapted from Platinum Banner's tools/pc-route/Play-Destiny.ps1 (xpbeats00-sudo). That script
  carried its own copy of the start-up; this one only chooses which of this repository's scripts to
  run, and with what:

    orbit     tools/ps4_setup/d1-full-game.ps1 -Profile tools/launcher/session-base.env: the geared
              Guardian at orbit with the Director open. The geared profile gets the completion flags
              tools/ps4_setup/d1-geared-profile-flags.ps1 sets, so the character screen draws the
              Guardian (built once; the stock geared profile is served if it cannot be built).
    mission1  A Guardian Rises, hand-played: tools/ps4_setup/d1-agr-run.ps1 with
              ps4/fixtures/56578/mission/agr-steps-hand-played.txt, and
              tools/ps4_setup/d1-agr-postgame-watch.ps1 beside it for the post-game screens.
    tower     The route lab run ec1 proved: A Guardian Rises started at its last phase
              (D1_AH_SCRIPTS_START_PHASE=164:6), its real scripted completion, the rewards screen, CONTINUE
              (hold triangle), the reveal (165) and Tower North. It is d1-full-game.ps1 on the full-game
              profile (the script bridge: node, the tiger checkout and the bundle export, D1_BUNDLES_DIR),
              with the tutorial Guardian served as gh2.ps1 serves it. The start-phase activity table is
              the committed ps4/fixtures/56578/scripts/activities.txt with the `regions=5:104,6:105` entry
              of AGR's phases 5 and 6 (the bridge's own phase log lines; docs/STATUS.md,
              notes/ps4-56578-story-missions-2026-11-05.md) added to its row 164, staged beside the run.
              "Tower characters" (on unless D1_LAUNCHER_TOWER_NPCS=0) also places the
              characters of all three Tower areas, in this session and in orbit (This PC servers):
              tools/ps4_setup/d1-tower-npcs.py into a staged copy of the mission folder whose
              world-table-cine-live.txt Tower rows name the new list, with D1_AH_SENSOR_AUTHORITY=3,1,0. The
              mission1 session on This PC (a tester release's Tower too) does the same with world-table-tower.txt.

  Settings: -Settings is a file of D1_KEY=VALUE lines (the launcher's launcher.env). Each emulator knob is
  passed as an optional (`?`) line of a generated profile that includes the session's own, so an emulator
  build that lacks a knob drops it and reports it instead of refusing to start (orbit and tower), and as
  an environment variable of the emulator for the mission1 session. An empty value unsets the knob, except D1_FPS: empty is "Default" and is skipped, so the profile's frame rate (60) stays; 0 is uncapped. Keys
  that start with D1_LAUNCHER_ are the launcher's own and are not passed on. The knobs and where they are
  documented: tools/launcher/README.md.
  -Activity <index> plays one story mission, strike or raid from tools/launcher/activities.tsv (its 56578 index) instead of
  A Guardian Rises: it is valid only with -Session mission1, else this script stops with a message. On This PC d1-this-pc-scripts.py
  --activity sets it up; for hosted servers (dev keys only) the relay client is told with `--activity`. The Discord
  status is the activity's name. 0 (the default) is no activity.
  Every session also sets D1_DISCORD=1 (0 when the settings turn it off: D1_LAUNCHER_DISCORD=0) and D1_DISCORD_STATE (the session's name) unless the settings give them.
  -PlayTrace (the launcher passes it exactly while the tester terms are accepted) makes every session, on our servers and on This PC, set
  D1_PLAYTRACE=<folder>\playtrace.txt for the emulator: orbit and tower record into the run folder beside the emulator log (<run>\boot, named
  with the run's ${RUN} placeholder); mission1 into its session folder (<staging>\<name>), because the contained boot's own folder is named
  only when it starts. The lab does not pass it: no play trace unless a D1_PLAYTRACE setting asks.

  This script changes no firewall rule, adapter, hosts entry or system setting. This PC sessions pass the contained boot
  -LocalContained: an emulator with its own contained network needs nothing set up. With an older one the boot checks the lab
  network and refuses to start without it (tools/ps4_setup/d1-lab-net.cmd, set up once by you; docs/full-game-test.md).

  -DryRun prints what would run, and starts nothing and writes nothing in the lab (the generated
  profile of a dry run goes to the temp folder and is removed).
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('orbit', 'mission1', 'tower', 'together')][string]$Session,
    [ValidatePattern('^[A-Za-z0-9_-]{1,64}$')][string]$Name = ('play-' + (Get-Date).ToString('yyyyMMdd-HHmmss')),
    # D1_KEY=VALUE lines written by the Settings window (empty or missing: the profile's own values).
    [string]$Settings = '',
    # The launch profile (or D1_LAUNCHER_PROFILE): a name in ps4/profiles or a path. The default for orbit
    # and mission1, session-base.env beside this script, is lab-base.env (the geared Guardian) with the PC
    # client's emulator knobs; the tower session uses ps4/profiles/full-game.env (the script bridge).
    [string]$Profile = '',
    # Session length in minutes (the contained boot stops the emulator and servers after it); 0 = no limit, as in the original game.
    [int]$Minutes = 0,
    # A story mission, strike or raid from tools/launcher/activities.tsv (its 56578 index); 0 = none. Mission 1 on hosted servers only.
    [int]$Activity = 0,
    # The local port the launcher chose for the item manager on Our servers (the relay client's --items-port); 0 = none. Hosted only.
    [int]$ItemsPort = 0,
    # Record a play trace (D1_PLAYTRACE) for the session: the launcher passes it while the tester terms are accepted.
    [switch]$PlayTrace,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
$Repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
# This start runs d1native (Settings "Run without the emulator"): the launcher sets D1_LAUNCHER_NATIVE=1 and D1_SHADPS4=<release>\bin\native for it, and
# only both together count, so a variable of the player's own shell does not change a start.
$nativeRun = $env:D1_LAUNCHER_NATIVE -eq '1' -and $env:D1_SHADPS4 -and ([IO.Path]::GetFullPath($env:D1_SHADPS4).TrimEnd('\') -ieq (Join-Path $Repo 'bin\native'))
$Setup = Join-Path $Repo 'tools\ps4_setup'
. (Join-Path $Setup 'D1Paths.ps1')
. (Join-Path $Setup 'D1Sfo.ps1')

# A location, or its placeholder in a dry run when it is not set up on this machine.
function Get-Loc([string]$Location, [string]$Child = '') {
    try { if ($Child) { Get-D1Path $Location $Child } else { Get-D1Path $Location } }
    catch {
        if (-not $DryRun) { throw }
        $p = "<D1_$($Location.ToUpperInvariant())>"
        if ($Child) { "$p\$Child" } else { $p }
    }
}
function Show-Command([string]$Why, [string[]]$Words) {
    $quoted = $Words | ForEach-Object { if ($_ -match '[\s"]') { '"' + $_.Replace('"', '\"') + '"' } else { $_ } }
    "would run ($Why): " + ($quoted -join ' ')
}

# -- the settings -----------------------------------------------------------------------------------
$knobs = [ordered]@{}
$own = [ordered]@{}
# Where the servers run (D1_SERVERS: local or hosted), the relay's address (D1_RELAY_URL, the older way to give it) and D1_LOCAL_RELAY_URL
# (a relay on this PC's own loopback address: the launcher uses it instead of asking the website for one):
# the session's own choice, never an emulator knob.
$hosting = [ordered]@{}
# Why a numeric knob's value cannot be used ('' = fine); the same ranges as the launcher's own check (session.cpp).
function Get-KnobProblem([string]$Key, [string]$Value) {
    function Test-Whole([long]$Lo, [long]$Hi, [bool]$AllowEmpty, [long[]]$Also = @()) {
        if ($Value -eq '') { if ($AllowEmpty) { return '' } else { return 'needs a number' } }
        $n = 0L
        if (-not [long]::TryParse($Value, [ref]$n)) { return 'is not a whole number' }
        if ($Also -contains $n) { return '' }
        if ($n -lt $Lo -or $n -gt $Hi) { return "is out of range $Lo-$Hi" }
        ''
    }
    switch ($Key) {
        'D1_FPS' { return (Test-Whole 10 1000 $true @(0)) }
        'D1_FPS_FLOOR' { return (Test-Whole 10 60 $true) }
        'D1_FPS_FAST_GUARD' { if ($Value -in '', '1', '2') { return '' } else { return 'must be 1, 2 or empty' } }
        'D1_LAUNCHER_WIDTH' { return (Test-Whole 640 7680 $false) }
        'D1_LAUNCHER_HEIGHT' { return (Test-Whole 360 4320 $false) }
        'D1_FULLSCREEN' { if ($Value -in '', 'off', 'borderless', 'exclusive') { return '' } else { return 'must be off, borderless or exclusive' } }
        { $_ -in 'D1_MOUSE_LOOK_SENS', 'D1_MOUSE_ADS_SENS' } {
            if ($Value -eq '') { return '' }
            $d = 0.0
            if ([double]::TryParse($Value, [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$d) -and $d -gt 0 -and $d -le 100) { return '' }
            return 'must be a number above 0 and up to 100'
        }
    }
    ''
}
# -Activity: the row of activities.tsv (index kind name identifier unlock lab; '#' lines are comments), checked here so that a bad index
# stops the start before anything runs. The session and the servers are checked once the servers' mode is known (below).
$activityName = ''
if ($Activity -ne 0) {
    if ($Activity -lt 0) { throw "-Activity $Activity is not valid: it is a positive activity index from tools/launcher/activities.tsv." }
    $activityFile = Join-Path $PSScriptRoot 'activities.tsv'
    if (-not (Test-Path -LiteralPath $activityFile -PathType Leaf)) { throw "-Activity ${Activity}: tools/launcher/activities.tsv is missing." }
    $activityRow = $null
    foreach ($row in ([IO.File]::ReadAllText($activityFile).TrimStart([char]0xFEFF) -split "`r?`n")) {
        if (-not $row.Trim() -or $row.TrimStart().StartsWith('#')) { continue }
        $cols = $row -split "`t"
        if ($cols.Count -ge 6 -and $cols[0].Trim() -eq "$Activity") { $activityRow = $cols; break }
    }
    if (-not $activityRow) { throw "-Activity $Activity is not in tools/launcher/activities.tsv." }
    $activityName = $activityRow[2].Trim()
}
# The settings file is written by a program but may be edited by hand: it is read tolerantly (a BOM, blanks
# around the key and the value), and a line that is not D1_KEY=VALUE or a value out of range is skipped with a warning.
$localPlayerName = ''
if ($Settings -and (Test-Path -LiteralPath $Settings -PathType Leaf)) {
    $text = [IO.File]::ReadAllText($Settings).TrimStart([char]0xFEFF)
    $n = 0
    foreach ($raw in ($text -split "`r?`n")) {
        $n++
        $line = $raw.Trim()
        if (-not $line -or $line.StartsWith('#')) { continue }
        if ($line -notmatch '^(D1_[A-Z0-9_]+)\s*=\s*(.*?)\s*$') { Write-Warning "launcher.env line ${n}: ignored (not D1_KEY=VALUE)"; continue }
        $key = $Matches[1]; $value = $Matches[2]
        # An empty D1_FPS is "Default" (older Settings saves wrote it): the profile's own value stays, it is not unset.
        if ($key -eq 'D1_FPS' -and $value -eq '') { continue }
        if ($key -in 'D1_SERVERS', 'D1_RELAY_URL', 'D1_LOCAL_RELAY_URL') { $hosting[$key] = $value; continue }
        # D1: the player's own name for a This PC session (the item manager writes it); checked as the boot checks it.
        if ($key -eq 'D1_PLAYER_NAME') { $localPlayerName = $value; continue }
        $problem = Get-KnobProblem $key $value
        if ($problem) { Write-Warning "launcher.env line ${n}: $key $problem; ignored"; continue }
        if ($key.StartsWith('D1_LAUNCHER_')) { $own[$key] = $value } else { $knobs[$key] = $value }
    }
}
# The F10 teleport is for This PC only: Our servers are the original game. The launcher says which place this is in D1_LAUNCHER_SERVERS.
# An empty value unsets: the knob is also removed from an emulator environment the launcher or the user's shell already carries.
if ($env:D1_LAUNCHER_SERVERS -ne 'this-pc') { $knobs['D1_TELEPORT'] = '' }
# Launcher sessions always have the D1 Video controls (the F10 panel), at 1920x1080 too, whatever launcher.env says: older Settings
# saves wrote D1_VIDEO=0 at that size. The lab profiles (lab-base.env) keep them off; this script's sessions are the launcher's.
# The emulator takes D1_FPS over a frame rate saved in config.json, and the launcher writes the render size for the session.
$knobs['D1_VIDEO'] = '1'
# d1native's button prompts have a setting of their own (F10), so the switch being off must be said: nothing set means that one decides.
if ($nativeRun -and -not $knobs['D1_KBM_PROMPTS']) { $knobs['D1_KBM_PROMPTS'] = '0' }
# The Settings' game language, under the launcher's own name as on Linux: for d1native (the emulator reads it from config.json) and for the
# voices of This PC's servers (Start-D1ContainedBoot.ps1 Get-D1VoiceManifest).
if ($own['D1_LAUNCHER_LANGUAGE']) { $knobs['D1_LAUNCHER_LANGUAGE'] = $own['D1_LAUNCHER_LANGUAGE'] }
# Its render size: the Settings one, under d1native's own name (the emulator reads it from config.json).
if ($nativeRun -and -not $knobs['D1_RESOLUTION']) { $knobs['D1_RESOLUTION'] = if ($own['D1_LAUNCHER_WIDTH'] -and $own['D1_LAUNCHER_HEIGHT']) { "$($own['D1_LAUNCHER_WIDTH'])x$($own['D1_LAUNCHER_HEIGHT'])" } else { '1920x1080' } }
# Discord rich presence ("Destiny 1 Reimagined", with the session as its state line): on unless the settings say
# D1_DISCORD=0; a D1_DISCORD_STATE or D1_DISCORD_APP_ID there wins. An emulator build without these knobs ignores them.
# The Settings switch "Show what I'm playing in Discord" is D1_LAUNCHER_DISCORD (0 = off; the launcher's own key, so it is in $own).
if ($own['D1_LAUNCHER_DISCORD'] -eq '0') { $knobs['D1_DISCORD'] = '0' }
elseif (-not $knobs.Contains('D1_DISCORD') -or $knobs['D1_DISCORD'] -eq '') { $knobs['D1_DISCORD'] = '1' }
# The Settings switch "Connect straight to other players" (D1_LAUNCHER_DIRECT, 0 = off): the relay client reads D1_DIRECT.
# In the environment, not a knob: no emulator has it, so a profile drops it and the relay client would never see it.
$env:D1_DIRECT = if ($own['D1_LAUNCHER_DIRECT'] -eq '0') { '0' } else { '1' }
# Hosted servers: the relay client writes the live status into the emulator's D1_DISCORD_STATUS_FILE; it gets both knobs by
# inheriting the boot's environment (Start-D1ContainedBoot.ps1), so nothing is passed to it here.
if (-not $knobs.Contains('D1_DISCORD_STATE')) {
    $knobs['D1_DISCORD_STATE'] = switch ($Session) { { $_ -in 'orbit', 'together' } { 'In orbit' } 'mission1' { if ($activityName) { $activityName } else { 'A Guardian Rises' } } 'tower' { 'The Tower' } }
}

# The profile's [emulator] knobs, resolved the way d1-full-game.ps1 reads them (includes, later wins).
function Read-EmulatorKnobs([string]$Path, [string[]]$Stack = @()) {
    $out = [ordered]@{}
    if ($Stack -contains $Path) { throw "profile include cycle at $Path" }
    $section = ''
    foreach ($raw in Get-Content -LiteralPath $Path) {
        $line = $raw.Trim()
        if (-not $line -or $line.StartsWith('#')) { continue }
        if ($line -match '^@include\s+(\S+)$') {
            $inc = Join-Path (Split-Path $Path) $Matches[1]
            foreach ($e in (Read-EmulatorKnobs $inc ($Stack + $Path)).GetEnumerator()) { $out[$e.Key] = $e.Value }
            continue
        }
        if ($line -match '^\[(\w+)\]$') { $section = $Matches[1]; continue }
        if ($section -ne 'emulator') { continue }
        if ($line -match '^\??([A-Za-z_][A-Za-z0-9_]*)=(.*)$') {
            $key = $Matches[1]; $value = $Matches[2]
            # A value with a ${PLACEHOLDER} names a lab path: the lab scripts expand those, this does not.
            if ($value -notmatch '\$\{') { $out[$key] = $value }
        }
    }
    $out
}
function Resolve-Profile([string]$Wanted) {
    if (Test-Path -LiteralPath $Wanted -PathType Leaf) { return (Resolve-Path -LiteralPath $Wanted).Path }
    $found = @((Join-Path $Repo "ps4\profiles\$Wanted"), (Join-Path $Repo "ps4\profiles\$Wanted.env")) |
        Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
    if (-not $found) { throw "profile not found: $Wanted (looked in ps4\profiles)" }
    $found
}
# Where the servers run (see the hosted-servers block below for the rule). Decided here because the Tower on our servers is Mission 1's
# own start (the hosted set plays Mission 1, then goes on to the Tower): it takes Mission 1's branch and profile, with the relay session 'tower'.
$Hosted = (Resolve-D1ServersMode $(if ($hosting.Contains('D1_SERVERS')) { $hosting['D1_SERVERS'] } else { '' })) -eq 'hosted'
# Playing on a friend's PC, or having friends on this one (d1-link; the launcher sets D1_LAUNCHER_FRIENDS for this script only). A host runs This PC's
# servers; a friend connects as to Our servers, through d1-link's port on this PC. The boot does the rest.
# 'serve': the relay client of a running game starts this script again, for the servers alone: this PC goes on for the players of Our servers
# (docs/players-pcs-take-over.md). It wants them until it closes this script's input.
$friends = if ($env:D1_TAKEOVER_STORE) { 'serve' } else { [string]$env:D1_LAUNCHER_FRIENDS }
if ($friends -notin '', 'host', 'join', 'serve') { throw "D1_LAUNCHER_FRIENDS is 'host' or 'join', not '$friends'" }
if ($friends) {
    if ($Session -ne 'orbit' -or $Activity -ne 0) { throw 'Playing with friends starts in orbit.' }
    $Hosted = $friends -eq 'join'
    if ($Hosted) { $Session = 'together' }
}
$noIdleKick = -not $Hosted -and $friends -ne 'serve' -and $own['D1_LAUNCHER_NO_IDLE_KICK'] -and $own['D1_LAUNCHER_NO_IDLE_KICK'] -ne '0'
$ascendToLight = -not $Hosted -and $friends -ne 'serve' -and $own['D1_LAUNCHER_ASCEND_TO_LIGHT'] -and $own['D1_LAUNCHER_ASCEND_TO_LIGHT'] -ne '0'
# This PC has one set of Guardians. A player who only has the one of the former Test choice goes on with a copy of it: their Test folder
# stays as it is. Not after "Start over" (it leaves player-store.<time>): that player wants a new one.
if (-not $Hosted -and -not $DryRun -and $friends -ne 'serve') {
    $store = Join-Path (Get-D1UserFolder $env:LOCALAPPDATA) 'player-store'
    if ((Test-Path "$store-test/account-*.json") -and -not (Test-Path "$store/account-*.json") -and -not (Test-Path "$store.*")) {
        try {
            New-Item -ItemType Directory -Force $store | Out-Null
            Copy-Item "$store-test/*" $store -Recurse -Force
            'Your Test Guardian on This PC is now your Guardian here.'
        } catch {
            Remove-Item "$store/account-*.json" -ErrorAction SilentlyContinue
            "Your Test Guardian on This PC could not be copied; it is still in $store-test. $($_.Exception.Message)"
        }
    }
}
if ($Activity -ne 0 -and $Session -ne 'mission1') { throw "-Activity $Activity needs -Session mission1: a story mission, strike or raid plays on the Mission 1 session (this one is $Session)." }
if ($Activity -ne 0 -and -not $Hosted) { $Session = 'orbit' }   # a picked mission on This PC starts as Orbit does, with its own scripts and Guardian
$shared = $Session -eq 'together'   # Our servers' shared set
if ($shared -and -not $Hosted) { throw "-Session $Session needs hosted servers (our servers): Play together is not on This PC." }
if ($ItemsPort -ne 0 -and (-not $Hosted -or $ItemsPort -lt 1 -or $ItemsPort -gt 65535)) { throw "-ItemsPort $ItemsPort is not valid: the item manager's local port is 1-65535 and needs hosted servers (our servers)." }
# #660 A tester release's Tower is Mission 1's own start on either servers: the player plays Mission 1, the post-game watch
# publishes the rewards screens and CONTINUE goes to the Tower (activity 165 on world-table-tower.txt). The lab's tower stays d1-full-game.ps1's.
$missionTower = $Session -eq 'tower' -and (Test-D1TesterMode)
# As our servers' mission1 and tower sets, which have no script bridge either: these sessions run on their own step lists.
if (-not $Hosted -and -not $DryRun -and ($Session -eq 'mission1' -or $missionTower)) { 'Mission scripts: off for this session. Mission 1 and the Tower play without them: start Orbit for the other missions.' }
$hostedTower = $Hosted -and $missionTower
if (-not $Profile) { $Profile = $env:D1_LAUNCHER_PROFILE }
if (-not $Profile) { $Profile = Join-Path $PSScriptRoot $(if ($Session -eq 'tower' -and -not $missionTower) { 'session-tower.env' } else { 'session-base.env' }) }
$profilePath = Resolve-Profile $Profile
$statusFilePath = if ($knobs.Contains('D1_DISCORD_STATUS_FILE')) {
    $knobs['D1_DISCORD_STATUS_FILE']
} else {
    Join-Path (Get-Loc Staging) "$Name\discord-status.json"
}

$pwsh = (Get-Process -Id $PID).Path

# -- hosted servers: the relay stands in for the local servers (hosted servers, "the VPS") ---------------------
# Hosted mode starts d1-relay client (Start-D1ContainedBoot.ps1 -Hosted) instead of the servers. Where the emulator's exe carries its
# own contained network the boot uses that (no lab adapter, firewall rule or hosts entry); an older one takes the lab network as before.
# The mode: launcher.env's D1_SERVERS (local or hosted) if it is there and not empty; otherwise hosted in tester mode and local
# in the lab (Resolve-D1ServersMode, D1Paths.ps1: the same rule the launcher uses).
# The mode is decided by launcher.env and tester mode alone: an ambient D1_SERVERS or D1_RELAY_* in this environment is neither read nor
# passed on to the emulator or the servers.
foreach ($ambient in @(Get-ChildItem env: | Where-Object { $_.Name -eq 'D1_SERVERS' -or $_.Name -like 'D1_RELAY_*' })) { Remove-Item -Path "env:$($ambient.Name)" }
# D1_PLAYER_NAME reaches the boot only from the launcher's hosted child environment; a This PC session never takes one from the tester's own.
# D1: a This PC session signs in with launcher.env's D1_PLAYER_NAME when it is a valid name (the local servers get the
# same name as --npid, so the Guardian stays the knobs' own); otherwise the default, as before.
if (-not $Hosted) {
    Remove-Item -Path env:D1_PLAYER_NAME -ErrorAction SilentlyContinue
    if ($localPlayerName -cmatch '^[A-Za-z0-9_-]{3,16}\z') { $env:D1_PLAYER_NAME = $localPlayerName }
}
# The relay's address: D1_LAUNCHER_RELAY_URL in this script's environment (the launcher sets it for this script only), else launcher.env's
# D1_RELAY_URL. It goes on from script to script in the environment under that name, never as an argument, -Set value, profile, receipt,
# dry-run line, log or error text: only d1-relay.exe's own command line carries it, and the contained boot takes it out of the
# environment before the emulator starts. Everywhere else it is shown as (hidden).
$relayUrl = if ($env:D1_LAUNCHER_RELAY_URL) { $env:D1_LAUNCHER_RELAY_URL } elseif ($hosting['D1_RELAY_URL']) { $hosting['D1_RELAY_URL'] } else { '' }
Remove-Item -Path env:D1_LAUNCHER_RELAY_URL -ErrorAction SilentlyContinue
# D1_LOCAL_RELAY_URL (launcher.env; hosted mode only): the tester's own relay. The grammar (the same in d1l::parseLocalRelay of the launcher, in
# d1-relay's url_allowed and in Start-D1ContainedBoot.ps1): ws or wss in any letter case, a host that is exactly 127.0.0.1, localhost or [::1],
# an optional :port of 1 to 5 digits with a value of 1 to 65535, then nothing or a path starting with /; printable ASCII, no blanks, quotes or
# backslash, at most 512 bytes. A plain ws:// to any other host is refused (the tester key would cross the network in clear). When the setting
# is set it is the address, and a bad value stops the start: it never falls back to another relay. (A launcher.env that cannot be read stops
# this script at the read above: ReadAllText throws, so a setting is never missed silently.) Returns the reason, '' when the address is fine.
function Get-D1LocalRelayProblem([string]$Url) {
    if ($Url.Length -gt 512) { return 'the address is too long' }
    if ($Url -cmatch '[^\x21-\x7E]' -or $Url -match '["''`\\]') { return 'the address has a character that is not allowed' }
    if ($Url -notmatch '^(?i)wss?://') { return 'it must start with ws:// or wss://' }
    $rest = $Url -replace '^(?i)wss?://', ''
    $slash = $rest.IndexOf('/')
    $authority = if ($slash -lt 0) { $rest } else { $rest.Substring(0, $slash) }
    if ($authority -notmatch '^(?i)(127\.0\.0\.1|localhost|\[::1\])(?::([0-9]{1,5}))?$') {
        if ($authority -match '^(?i)(127\.0\.0\.1|localhost|\[::1\]):') { return 'the port is not valid' }
        return 'the host must be 127.0.0.1, localhost or [::1]'
    }
    if ($Matches[2] -and ([int]$Matches[2] -lt 1 -or [int]$Matches[2] -gt 65535)) { return 'the port is not valid' }
    ''
}
if ($friends -eq 'join') { $relayUrl = 'ws://127.0.0.1:47711/relay/v1' }   # d1-link's port (Start-D1ContainedBoot.ps1)
elseif ($Hosted -and $hosting['D1_LOCAL_RELAY_URL']) {
    $relayUrl = $hosting['D1_LOCAL_RELAY_URL']
    $why = Get-D1LocalRelayProblem $relayUrl
    if ($why) { throw "D1_LOCAL_RELAY_URL in launcher.env is not a local address: $why" }
}
# A plain ws:// address (from any of the three ways to give one) is for this PC's own loopback address only; wss:// is as before.
if ($Hosted -and $relayUrl -match '^(?i)ws://' -and (Get-D1LocalRelayProblem $relayUrl)) {
    throw 'Hosted servers: a plain ws:// relay address must be 127.0.0.1, localhost or [::1].'
}
# The boot reports the outcome of a hosted start here (ready, server-full, unknown-key or failed); this script reads it after the start
# (Wait-HostedOutcome), so that the relay's exact refusals end this script with their own code (Exit-Session's table), whatever session it is.
$statusFile = ''
# The install id: one lowercase UUIDv4 line, made once and kept. -NoWrite (a dry run) makes none.
function Get-D1InstallId([string]$Path, [switch]$NoWrite) {
    if (Test-Path -LiteralPath $Path -PathType Leaf) {
        $first = @(Get-Content -LiteralPath $Path -TotalCount 1 -ErrorAction SilentlyContinue)[0]
        $id = if ($first) { $first.Trim().TrimStart([char]0xFEFF) } else { '' }
        if ($id -cmatch '^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$') { return $id }
    }
    $id = [guid]::NewGuid().ToString()
    if (-not $NoWrite) {
        New-Item -ItemType Directory -Force (Split-Path $Path) | Out-Null
        [IO.File]::WriteAllText($Path, $id + "`n", (New-Object Text.UTF8Encoding($false)))
    }
    $id
}
# The release version for the relay ('' when this is a developer checkout): RELEASE.txt's first line.
function Get-D1ReleaseVersion([string]$ReleaseFile) {
    if (-not (Test-Path -LiteralPath $ReleaseFile -PathType Leaf)) { return '' }
    $first = @(Get-Content -LiteralPath $ReleaseFile -TotalCount 1)[0]
    if ($first -match 'tester release (\S+)') { $Matches[1] } else { '' }
}
if ($friends) {
    $env:D1_LAUNCHER_FRIENDS = $friends
    $env:D1_LAUNCHER_FRIENDS_DIR = if ($friends -eq 'serve') { Split-Path $env:D1_TAKEOVER_STORE } else { Join-Path (Get-D1UserFolder $env:LOCALAPPDATA) 'friends' }
    $env:D1_LAUNCHER_FRIENDS_RELEASE = Get-D1ReleaseVersion (Join-Path $Repo 'RELEASE.txt')
    if (-not $DryRun) { New-Item -ItemType Directory -Force $env:D1_LAUNCHER_FRIENDS_DIR | Out-Null }
}
# What the relay client needs to go on without Our servers, in the environment. A PC without the servers, or not prepared for them yet, can't run
# them for the others; the second is then done beside this session, for the next one.
function Set-D1TakeOver([string]$Dir) {
    $env:D1_TAKEOVER_DIR = $Dir   # the native game reads it too
    Remove-Item -LiteralPath (Join-Path $Dir 'moved') -ErrorAction SilentlyContinue
    $env:D1_TAKEOVER_SERVE = $null
    try {
        $bin = Get-D1ServerBin
        if ((Test-D1Wine) -or -not $bin -or @('shadnet-server', 'd1-responder', 'd1-activity-host', 'd1-pkg' | Where-Object { -not (Test-Path -LiteralPath (Join-Path $bin "$_.exe")) }).Count) { return }
        if ((Test-Path -LiteralPath (Get-D1ManifestPath)) -and (Test-Path -LiteralPath (Get-D1Path Elf))) {
            $words = @($pwsh, '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $PSCommandPath, '-Session', 'orbit', '-Name', 'take-over')
            if ($Settings) { $words += '-Settings', $Settings }
            $env:D1_TAKEOVER_SERVE = ConvertTo-Json -Compress -InputObject $words
        } else {
            $words = '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $Setup 'd1-tester-setup.ps1'), '-MakeManifest'
            $p = Start-Process -FilePath $pwsh -WindowStyle Hidden -PassThru -ArgumentList @($words | ForEach-Object { ConvertTo-D1ProcessArg $_ })
            $p.PriorityClass = 'Idle'
        }
    } catch { Write-Warning "This PC can't run the servers for others: $($_.Exception.Message)" }
}
$relay = $null
if ($Hosted) {
    if (-not $relayUrl) { throw 'Hosted servers: no relay address set.' }
    $appData = Get-D1UserFolder $env:LOCALAPPDATA
    $keyFile = if ($friends) { Join-Path $env:D1_LAUNCHER_FRIENDS_DIR 'key.txt' } else { Join-Path $appData 'tester-key.txt' }
    # The key is only checked for being there; it is never printed, logged or copied, and the relay gets the file's path.
    $keyLine = if (Test-Path -LiteralPath $keyFile -PathType Leaf) { @(Get-Content -LiteralPath $keyFile -TotalCount 1)[0] } else { '' }
    if (-not $friends -and (-not $keyLine -or -not $keyLine.Trim())) { throw 'Hosted servers: no Guardian on this PC yet. Press Play in Destiny.exe.' }
    $relay = [ordered]@{
        KeyFile = $keyFile; Session = $Session
        InstallId = (Get-D1InstallId (Join-Path $appData 'install-id.txt') -NoWrite:$DryRun)
        Release = (Get-D1ReleaseVersion (Join-Path $Repo 'RELEASE.txt'))
    }
    if ($Session -eq 'together' -and -not $friends -and -not $DryRun) { Set-D1TakeOver (Join-Path $appData 'take-over') }
}

# The processes of THIS install that are still running: those named in $Names whose program file is inside one of $Folders (the
# install's own emulator and server folders). Another shadPS4 the player has open for something else is not ours and never blocks
# Play. A process whose path cannot be read is reported too (it may well be ours). Each result: Id, Name, Path.
# With no folders at all (the install's folders could not be read) it falls back to the old rule: every process with one of the names.
# Paths are compared in one form, the same as Destiny.exe's check: the final path of the opened file or folder (kernel32
# GetFinalPathNameByHandle: junctions, symbolic links and 8.3 short names resolved); failing that the long form (GetLongPathName);
# failing that the plain full path.
function ConvertTo-D1LongPath([string]$Path) {
    $full = [IO.Path]::GetFullPath($Path)
    if (-not $IsWindows -and $PSVersionTable.PSEdition -ne 'Desktop') { return $full }
    try {
        if (-not ('D1Win32Path' -as [type])) {
            Add-Type -Namespace '' -Name D1Win32Path -ErrorAction Stop -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode, SetLastError = true)]
public static extern System.IntPtr CreateFileW(string name, uint access, uint share, System.IntPtr security, uint disposition, uint flags, System.IntPtr template);
[System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
public static extern uint GetFinalPathNameByHandleW(System.IntPtr file, System.Text.StringBuilder path, uint size, uint flags);
[System.Runtime.InteropServices.DllImport("kernel32.dll")]
public static extern bool CloseHandle(System.IntPtr handle);
[System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
public static extern uint GetLongPathNameW(string shortPath, System.Text.StringBuilder longPath, uint size);
'@
        }
        $sb = New-Object System.Text.StringBuilder 32768
        # access 0, share read|write|delete, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS (a folder can be opened)
        $h = [D1Win32Path]::CreateFileW($full, 0, 7, [IntPtr]::Zero, 3, 0x02000000, [IntPtr]::Zero)
        if ($h -ne [IntPtr](-1)) {
            try { $n = [D1Win32Path]::GetFinalPathNameByHandleW($h, $sb, 32768, 0) } finally { [void][D1Win32Path]::CloseHandle($h) }
            if ($n -gt 0 -and $n -lt 32768) {
                $text = $sb.ToString()
                if ($text.StartsWith('\\?\UNC\')) { return '\\' + $text.Substring(8) }
                if ($text.StartsWith('\\?\')) { return $text.Substring(4) }
                return $text
            }
        }
        $sb.Clear() | Out-Null
        $n = [D1Win32Path]::GetLongPathNameW($full, $sb, 32768)
        if ($n -gt 0 -and $n -lt 32768) { return $sb.ToString() }
    } catch { }
    $full
}
function Get-D1OwnRunningProcess([string[]]$Names, [string[]]$Folders) {
    $roots = @($Folders | Where-Object { $_ } | ForEach-Object { (ConvertTo-D1LongPath $_).TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar })
    foreach ($proc in @(Get-Process -Name $Names -ErrorAction SilentlyContinue)) {
        $path = $null
        try { $path = $proc.Path } catch { $path = $null }
        if (-not $roots.Count) { [pscustomobject]@{ Id = $proc.Id; Name = $proc.ProcessName; Path = $path }; continue }
        if (-not $path) { [pscustomobject]@{ Id = $proc.Id; Name = $proc.ProcessName; Path = '' }; continue }
        $full = ConvertTo-D1LongPath $path
        foreach ($root in $roots) {
            if ($full.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) { [pscustomobject]@{ Id = $proc.Id; Name = $proc.ProcessName; Path = $full }; break }
        }
    }
}
function Get-D1OwnRunningText([object[]]$Found, [switch]$FoldersUnknown) {
    $parts = @($Found | ForEach-Object { "$($_.Name) (process id $($_.Id)$(if ($_.Path) { ', ' + $_.Path } else { ', its location could not be read' }))" })
    $lead = if ($FoldersUnknown) { "The install's emulator and server folders could not be read, so any program with these names counts as running" } else { "This install's own game or servers are still running" }
    "${lead}: $($parts -join '; '). Close the game window and wait a few seconds, then press Play again. If it does not go away, end that process in Task Manager.$(if (-not $FoldersUnknown) { ' Other emulator windows you have open are fine and are not touched.' })"
}
if (-not $DryRun -and $friends -ne 'serve') {   # those run beside this PC's own game
    $ownFolders = @()
    try { $ownFolders += Get-D1Path ShadPS4 } catch { }
    try { $sb = Get-D1ServerBin; if ($sb) { $ownFolders += $sb } else { $ownFolders += Get-D1Path Workspace 'd1-server\target\release' } } catch { }
    $ownNames = @('shadPS4', 'd1-activity-host', 'd1-responder', 'shadnet-server')
    if ($Hosted -or $friends) { $ownNames += 'd1-relay', 'd1-link' }
    $running = @(Get-D1OwnRunningProcess $ownNames $ownFolders)
    if ($running.Count) { throw (Get-D1OwnRunningText $running -FoldersUnknown:(-not $ownFolders.Count)) }
}
if ($Hosted -and -not $DryRun) {
    # The address and the status file travel in the environment to the boot (see above); nothing else carries them.
    $env:D1_LAUNCHER_RELAY_URL = $relayUrl
    $statusFile = Join-Path ([IO.Path]::GetTempPath()) "d1-hosted-status-$PID.txt"
    Remove-Item -LiteralPath $statusFile -Force -ErrorAction SilentlyContinue
    $env:D1_LAUNCHER_STATUS_FILE = $statusFile
}
# Hosted: how the start ended, from the boot's status file ('' = not written). Waits up to $Seconds for it (the relay answers in
# seconds; the caller's limit covers the relay's wait for a cold hosted set and the emulator's for its network line, D1Paths.ps1). 'server-full' is the relay's exact refusal: this script then ends with 75
# ("wait and start again"), with the relay stopped by the boot. Any other outcome keeps the exit code and text it always had.
function Wait-HostedOutcome([int]$Seconds) {
    $deadline = (Get-Date).AddSeconds($Seconds)
    do {
        if ($statusFile -and (Test-Path -LiteralPath $statusFile -PathType Leaf)) {
            Start-Sleep -Milliseconds 200   # the boot writes it whole (a rename); this is for the file system's sake
            return ((@(Get-Content -LiteralPath $statusFile -TotalCount 1 -ErrorAction SilentlyContinue)[0]) + '').Trim()
        }
        if ($Seconds -le 0) { break }
        if ($statusFile -and (Test-Path -LiteralPath "$statusFile.waiting")) { $deadline = (Get-Date).AddSeconds($Seconds) }   # nobody answers yet: no end to that wait but Cancel
        Start-Sleep -Milliseconds 500
    } while ((Get-Date) -lt $deadline)
    ''
}
# Status word the boot wrote -> exit code: 75 the relay said "refused: server full" (wait and start again), 76 "refused: unknown key".
$D1OutcomeExit = New-Object 'Collections.Generic.Dictionary[string,int]' ([StringComparer]::Ordinal)
$D1OutcomeExit['server-full'] = 75
$D1OutcomeExit['unknown-key'] = 76
function Exit-Session([int]$Code, [int]$WaitSeconds = 0) {
    if ($Hosted -and $statusFile) {
        $outcome = Wait-HostedOutcome $WaitSeconds
        Remove-Item -LiteralPath $statusFile, "$statusFile.waiting" -Force -ErrorAction SilentlyContinue
        if ($D1OutcomeExit.ContainsKey($outcome)) { exit $D1OutcomeExit[$outcome] }
        # The boot reported a failure (the relay or the emulator's contained network): an error code, whatever the script before returned.
        # So did a boot that said nothing in all that time: the launcher then stops what is still there.
        if ($Code -eq 0 -and ($outcome -ceq 'failed' -or ($WaitSeconds -gt 0 -and $outcome -eq ''))) { exit 1 }
    }
    exit $Code
}

# Settings "Tower characters" (on unless set to 0, #1091): the characters of all three Tower areas. The hand world
# tables name the Tower North list only, so without this the plaza's and the hangar's vendors (the Cryptarch, the
# Postmaster, the Gunsmith...) are not there. A copy of the fixtures' mission folder gets the all-areas list and a
# table naming it ($Option: --orbit-table or --world-table, which table $Table is). Returns that table's path, or
# nothing when the setting is off or anything is missing or fails. Hosted sessions serve their own Tower.
function New-D1TowerTable([string]$Option, [string]$Table) {
    if ($Hosted -or $own['D1_LAUNCHER_TOWER_NPCS'] -eq '0') { return }
    $stage = Join-Path (Get-Loc Staging) 'launcher'
    $stageMission = Join-Path $stage 'mission'
    $npcTool = Join-Path $Setup 'd1-tower-npcs.py'
    # The release brings its own Python; a checkout uses the one on PATH. Without one the session still starts.
    $python = Join-Path $Repo 'bin\python\python.exe'
    if (-not (Test-Path -LiteralPath $python)) { $python = (Get-Command python -ErrorAction SilentlyContinue).Source }
    if (-not $python) {
        $m = 'Tower characters: no Python found, so the Tower keeps only its first area''s characters'
        if ($DryRun) { $script:planned += $m } else { Write-Warning $m }
        return
    }
    $Fix = Get-Loc Fixtures
    if (-not (Test-Path -LiteralPath $npcTool)) {
        $m = "MISSING tools/ps4_setup/d1-tower-npcs.py (PR #438: not in this checkout; update the checkout or turn Tower characters off)"
        if ($DryRun) { $script:planned += $m } else { Write-Warning $m.Substring(8); return }
    }
    $list = 'sensor-clients-city_tower_all-areas.txt'
    $tablePath = Join-Path $stageMission $Table
    $script:planned += "would copy $(Join-Path $Fix 'mission') to $stageMission, run: python -I $npcTool --out $(Join-Path $stageMission $list) $Option $tablePath --fixtures $Fix"
    # On by default, so a failure here costs the extra characters, never the session.
    if (-not $DryRun) { try {
        if (Test-Path -LiteralPath $stageMission) { Remove-Item -LiteralPath $stageMission -Recurse -Force }
        New-Item -ItemType Directory -Force $stage | Out-Null
        Copy-Item -LiteralPath (Join-Path $Fix 'mission') -Destination $stageMission -Recurse
        & $python -I $npcTool --out (Join-Path $stageMission $list) $Option $tablePath --fixtures $Fix | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "d1-tower-npcs.py failed (exit $LASTEXITCODE)" }
    } catch {
        Write-Warning "Tower characters: $($_.Exception.Message) The Tower keeps only its first area's characters."
        return
    } }
    $tablePath
}

# -- orbit and tower (not the Tower on hosted servers, which is mission1 below): the lab's own launcher, d1-full-game.ps1 ------------------------------------------------
if (($Session -in 'orbit', 'tower' -or $shared) -and -not $missionTower) {
    $stage = Join-Path (Get-Loc Staging) 'launcher'
    $set = @()
    # Only a settings override is passed on. The default is the profile's own ${RUN}/discord-status.json (an output the run folder
    # holds, which the readiness check does not demand to exist); an absolute default in a staging folder that is not made yet made
    # the check refuse the start: "MISSING D1_DISCORD_STATUS_FILE".
    if ($knobs.Contains('D1_DISCORD_STATUS_FILE') -and $statusFilePath -and -not $Hosted) { $set += "server:D1_DISCORD_STATUS_FILE=$statusFilePath" }   # hosted sessions start no local servers
    # Settings "Frame rate above 30": the 60 Hz engine clock patch ([launch] CLIENT_PATCH; ${REPO} is expanded by d1-full-game.ps1).
    # A native start ($nativeRun) always takes this patch, which
    # carries the unsigned-manifest flag Our servers need (without it the game stops at the configuration-files error) and the clock d1native sets the rate on.
    if (($own['D1_LAUNCHER_FPS60'] -and $own['D1_LAUNCHER_FPS60'] -ne '0') -or $nativeRun) { $set += 'launch:CLIENT_PATCH=${REPO}/ps4/patches/CUSA00219-56578-lab-orbit-60hz.xml' }
    if ($Hosted) {
        $set += @('launch:HOSTED=1', "launch:RELAY_KEY_FILE=$($relay.KeyFile)",
            "launch:RELAY_INSTALL_ID=$($relay.InstallId)", "launch:RELAY_RELEASE=$($relay.Release)", "launch:RELAY_SESSION=$($relay.Session)")
        if ($ItemsPort -gt 0) { $set += "launch:RELAY_ITEMS_PORT=$ItemsPort" }   # d1-full-game.ps1 -> the boot's -RelayItemsPort (the relay client's --items-port)
    }
    # Settings "Never kick for inactivity": both idle limits at the most the client's signed milliseconds hold, 24 days.
    if ($noIdleKick) { $set += @("server:D1_INACTIVITY_MS=$([int]::MaxValue)", "server:D1_SOCIAL_INACTIVITY_MS=$([int]::MaxValue)") }
    # Settings "Year 1 gear can reach your Light": the responder's switch for "Ascend".
    if ($ascendToLight) { $set += 'server:D1_ASCEND_TO_LIGHT=1' }
    if (-not $Hosted) { $set += 'launch:LOCAL_CONTAINED=1' }   # This PC changes nothing in Windows: the boot's -LocalContained
    # This PC only: an address of its own, and new players start as a copy of yours, so the games of Add-LocalGuardians.ps1 can join.
    if (-not $Hosted) {
        $import = Join-Path $Repo 'tools\launcher\.generated\local-guardians.tsv'
        # in a dry run too: the launcher makes one before every start, and its check wants the file to be there
        if (-not (Test-Path -LiteralPath $import)) { New-Item -ItemType Directory -Force (Split-Path $import) | Out-Null; [IO.File]::WriteAllLines($import, [string[]]@('# player name<TAB>store folder to copy')) }
        $set += @('emulator:D1_NET_SELF=10.78.0.1', "server:D1_STORE_IMPORT=$import")
    }
    $planned = @()   # what a dry run says it would write

    if (($Session -eq 'orbit' -or $shared) -and $Hosted) { }   # the served Guardian is the hosted servers' own: nothing to build here
    elseif ($Session -eq 'orbit') {
        $gearedDir = Get-Loc Staging 'profile'
        $geared = Join-Path $gearedDir 'profile-geared-unlocked.bin'
        $flags = Join-Path $Setup 'd1-geared-profile-flags.ps1'
        # The profile is built once per staging folder, so a copy built by an older script keeps that script's
        # flags: before #706 the weapon slots stayed padlocked and the fixture's exotics (Gjallarhorn, Thousand
        # Yard Stare) sat hidden in them, refusing every other exotic. The build records the script's hash
        # next to the profile; a different hash (or none) builds it again.
        $stamp = "$geared.script-sha256"
        # A hash that cannot be read (a locked file) skips the check: the start goes on with the copy it has.
        $want = ''; $have = ''
        try { if (Test-Path -LiteralPath $flags) { $want = (Get-FileHash -LiteralPath $flags -Algorithm SHA256).Hash } } catch { $want = '' }
        try { if (Test-Path -LiteralPath $stamp) { $have = "$(Get-Content -LiteralPath $stamp -Raw)".Trim() } } catch { $have = '' }
        if ((Test-Path -LiteralPath $geared) -and $want -and $have -ne $want) {
            if ($DryRun) { $planned += "would rebuild $geared (built by an older d1-geared-profile-flags.ps1)" }
            else { Remove-Item -LiteralPath $geared, $stamp -Force -ErrorAction SilentlyContinue }
        }
        if (-not (Test-Path -LiteralPath $geared)) {
            if ($DryRun) { Show-Command 'once, if the geared profile is not built yet' @($pwsh, '-NoProfile', '-File', $flags) }
            else {
                try {
                    & $pwsh -NoProfile -File $flags; if ($LASTEXITCODE -ne 0) { throw "exit $LASTEXITCODE" }
                    if ($want -and (Test-Path -LiteralPath $geared)) { [IO.File]::WriteAllText($stamp, $want) }
                }
                catch {
                    # A build that failed after writing (its decode check) leaves no half-checked profile behind.
                    Remove-Item -LiteralPath $geared, $stamp -Force -ErrorAction SilentlyContinue
                    Write-Warning "The geared profile could not be built ($($_.Exception.Message)); serving the stock geared profile."
                }
            }
        }
        if (Test-Path -LiteralPath $geared) { $set += 'server:D1_PROFILE_FILE=${STAGING}/profile/profile-geared-unlocked.bin' }
    }
    else {
        # Lab run ec1 (build 56578, emulator fork d1 b5088541): mission 1 started at phase 6, the real completion,
        # CONTINUE, the reveal, Tower North. The start-phase table is the committed one plus the regions entry.
        $Fix = Get-Loc Fixtures
        $tableSrc = Join-Path $Fix 'scripts\activities.txt'
        $table = Join-Path $stage 'activities-start-phase-6.txt'
        $tableText = $null
        if (Test-Path -LiteralPath $tableSrc) {
            $rows = 0
            $tableText = (([IO.File]::ReadAllText($tableSrc) -replace "`r`n", "`n") -split "`n" | ForEach-Object {
                if ($_ -match '^164\s+act_cosmo_m0_highway\s' -and $_ -match '\sstart=113(\s|$)' -and $_ -notmatch '\sregions=') { $rows++; "$_ regions=5:104,6:105" } else { $_ }
            }) -join "`n"
            if ($rows -eq 0) {
                if ($DryRun) { $planned += "MISSING start-phase table: no `164 act_cosmo_m0_highway ... start=113` row without regions= in $tableSrc (the table changed?)" }
                else { throw "The start-phase activity table cannot be made: no '164 act_cosmo_m0_highway ... start=113' row without regions= in $tableSrc (the table changed?)." }
            }
        }
        else {
            if ($DryRun) { $planned += "MISSING activity table: $tableSrc" } else { throw "Missing $tableSrc" }
        }
        $planned += "would write: $table (ps4/fixtures/56578/scripts/activities.txt with regions=5:104,6:105 on its row 164)"
        $C = '${FIXTURES}/characters'
        $set += @(
            'server:D1_AH_SCRIPTS_START_PHASE=164:6',
            'server:D1_AH_SCRIPTS_ACTIVITIES=${STAGING}/launcher/activities-start-phase-6.txt',
            'server:D1_AH_SCRIPTS_LIST_RETRY=0',
            'server:D1_AH_SCRIPTS_START_DELAY=5',
            # The tutorial Guardian, as lab/gh2.ps1 serves it for the ending route.
            "server:D1_LOOT_GRANT=0x827dbaf0=0xd100000000000401:$C/grants/khvostov-3598.bin|$C/grants/profile-tutorial-th.bin",
            "server:D1_LOOT_GRANT_ROSTER=$C/roster-def1200-helm-saint14",
            "server:D1_PROFILE_FILE=$C/profile-tutorial-t.bin",
            "server:D1_INVENTORY=$C/inventory-tutorial",
            "server:D1_ROSTER_DIR=$C/rosters-f0-tutorial",
            'server:D1_UNLOCK_FLAGS=98,419,433,440,830,832,833,834,1761,2480,2539,2549,2667,2668,2669,2670,3520,3527,3531,3533,3534,3535,3536,3544,3558,3568,3587,3594,3595,3912,5015,5021,5436,5987,5998,6029,2566,3914,2161'
        )
        if (-not $DryRun) {
            New-Item -ItemType Directory -Force $stage | Out-Null
            [IO.File]::WriteAllText($table, $tableText + "`n")
        }
    }

    # a picked mission brings a world table of its own
    if (-not ($Activity -and -not $Hosted) -and (New-D1TowerTable '--orbit-table' 'world-table-cine-live.txt')) {
        $set += @('server:D1_AH_WORLD_TABLE=${STAGING}/launcher/mission/world-table-cine-live.txt', 'server:D1_AH_SENSOR_AUTHORITY=3,1,0')
    }

    # The mission scripts, with our servers' values (d1-this-pc-scripts.py says "Mission scripts: on" or why they are off, which the
    # launcher shows). Without them the session is session-base.env's: missions load, but nothing in them happens.
    $scriptsProfile = ''
    if ($Session -eq 'orbit' -and -not $Hosted) {
        $node = if ($env:D1_NODE) { $env:D1_NODE } else { Join-Path $Repo 'bin\node\node.exe' }
        $python = Join-Path $Repo 'bin\python\python.exe'
        if (-not (Test-Path -LiteralPath $python)) { $python = (Get-Command python -ErrorAction SilentlyContinue).Source }
        $out = Join-Path $stage 'mission-scripts.env'
        if ($DryRun) { $planned += "would run: python -I $(Join-Path $Setup 'd1-this-pc-scripts.py') --node $node --run $stage --activity $Activity --out $out (the mission scripts)" }
        elseif (-not $python) { 'Mission scripts: off for this session. No Python found.' }
        else {
            try {
                $game = Get-D1Path Game
                $dump = Resolve-D1Dump $game
                # d1-oracle and the plain ELF: for the patrols' beacons and chests
                $oracle = Get-D1ServerBin
                if ($oracle) { $oracle = Join-Path $oracle 'd1-oracle.exe' }
                & $python -I (Join-Path $Setup 'd1-this-pc-scripts.py') --node $node --run $stage --activity $Activity --out $out `
                    "--oracle=$oracle" "--eboot=$(if ($oracle) { Get-D1Path Elf })" `
                    --game $(if ($dump.Base) { $dump.Base } else { $game }) "--update=$($dump.Update)" | Out-Host
                if ($LASTEXITCODE -eq 0) { $scriptsProfile = [IO.File]::ReadAllText($out) }
                elseif ($LASTEXITCODE -ne 3) { "Mission scripts: off for this session. Their setup stopped (exit $LASTEXITCODE)." }   # 3: it said why itself
            }
            catch { "Mission scripts: off for this session. $($_.Exception.Message)" }
        }
        if ($Activity -and -not $scriptsProfile -and -not $DryRun) { throw 'This mission cannot start: see the line above.' }
    }

    # The settings' emulator knobs, every one optional (`?`): an emulator build without it drops it and says so.
    # d1-full-game.ps1's @include takes a name without blanks, so the generated profile sits in a folder beside
    # the base profile's (tools/launcher/.generated, git-ignored) and includes it by a relative name.
    $genDir = Join-Path $PSScriptRoot '.generated'
    $gen = Join-Path $genDir "settings-$Name.env"
    $includeName = if ((Split-Path $profilePath) -eq $PSScriptRoot) { '../' + (Split-Path $profilePath -Leaf) } else { $profilePath }
    if ($includeName -match '\s') { throw "The profile $profilePath is outside tools/launcher and its path has a blank, which d1-full-game.ps1's @include cannot take. Put the profile in tools/launcher or in a folder without blanks." }
    $genText = @('# Generated by tools/launcher/Start-D1Session.ps1 from the Settings window; every knob is optional.',
        "@include $includeName", '', $scriptsProfile, '[emulator]')
    foreach ($k in $knobs.Keys) { $genText += "# Destiny.exe Settings: $k"; $genText += "?$k=$($knobs[$k])" }
    # The tester terms are accepted: the play trace goes in the run folder, beside the emulator log (the run's boot folder). Last, so it wins.
    if ($PlayTrace) { $genText += '# Destiny.exe tester terms: D1_PLAYTRACE'; $genText += '?D1_PLAYTRACE=${RUN}/boot/playtrace.txt' }
    New-Item -ItemType Directory -Force $genDir | Out-Null
    [IO.File]::WriteAllLines($gen, $genText)
    try {
        $fullArgs = @('-NoProfile', '-File', (Join-Path $Setup 'd1-full-game.ps1'), '-Name', $Name, '-Profile', $gen)
        $set += "launch:MINUTES=$Minutes"
        $fullArgs += @('-Set', ($set -join ','))
        if ($DryRun) {
            $planned
            if ($Hosted) { "hosted servers: d1-relay.exe client --url (hidden) --key-file $($relay.KeyFile) --install-id $($relay.InstallId) --release `"$($relay.Release)`" --session $($relay.Session)$(if ($ItemsPort -gt 0) { " --items-port $ItemsPort" }) (no local server starts; the secret is not printed)" }
            "would write: $gen, a profile of the settings' knobs (all optional) with '@include $includeName' (a relative name, so a repository path with blanks works)"
            if ($PlayTrace) { 'play trace: D1_PLAYTRACE=<run folder>\boot\playtrace.txt (the run folder the emulator log goes to; the lab launcher expands the run''s ${RUN})' }
            Show-Command $Session (@($pwsh) + $fullArgs + '-DryRun')
            ''
            & $pwsh @fullArgs -DryRun
            exit $LASTEXITCODE
        }
        # The native game offers bots on This PC; on hosted servers it only plays those the server puts in a Crucible match.
        # It starts them itself (native/src/d1bots.c); for shadPS4 the boot does, on hosted servers.
        $env:D1_BOTS_PYTHON = $env:D1_BOTS_SCRIPT = $null
        $env:D1_BOTS_SERVER_FILL = $(if ($Hosted) { '1' })
        $python = Join-Path $Repo 'bin\python\python.exe'
        if (-not (Test-Path -LiteralPath $python)) { $python = (Get-Command python -ErrorAction SilentlyContinue).Source }
        if (($nativeRun -or $Hosted) -and $python) {
            $env:D1_BOTS_PYTHON = $python
            $env:D1_BOTS_SCRIPT = Join-Path $Repo 'lab\crucible-bots\bodylab\matchbots.py'
        }
        # The voices of This PC's servers follow the game language (Start-D1ContainedBoot.ps1 Get-D1VoiceManifest). d1-full-game.ps1
        # drops an optional [emulator] knob the game's program does not name, and shadPS4 (unlike d1native) does not name this one.
        if ($lang = $own['D1_LAUNCHER_LANGUAGE']) { $env:D1_LAUNCHER_LANGUAGE = $lang }
        if ($friends -eq 'serve') {
            $env:D1_LAUNCHER_SERVE_PID = "$PID"   # the servers end with this script, however it ends
            $null | & $pwsh @fullArgs -Only servers
            if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
            $boot = Join-Path (Get-ChildItem -LiteralPath (Join-Path (Get-Loc Staging) 'full-game') -Directory -Filter "*-$Name" | Sort-Object Name | Select-Object -Last 1).FullName 'boot'
            $closed = [Console]::OpenStandardInput().ReadAsync([byte[]]::new(1), 0, 1)
            $told = $false
            while (-not $closed.Wait(500)) {
                if (Test-Path -LiteralPath (Join-Path $boot 'servers-stopped.txt')) { exit 1 }
                if (-not $told -and (Test-Path -LiteralPath (Join-Path $boot 'servers.ready'))) {
                    $told = $true
                    [Console]::Out.WriteLine('d1-servers: ready 127.77.0.2 127.0.0.1 22000')   # $ContainedHost and $FriendsPortOffset of Start-D1ContainedBoot.ps1
                    [Console]::Out.Flush()
                }
            }
            New-Item -ItemType File -Force (Join-Path $boot 'stop') | Out-Null
            exit 0
        }
        & $pwsh @fullArgs
        $code = $LASTEXITCODE
        # A Guardian Rises' post-game screens in an Orbit session on This PC. The store is on, so this is the store-aware
        # watcher of the hosted sets, not d1-agr-postgame-watch.ps1 (its fixture profiles would replace a saved Guardian).
        if ($code -eq 0 -and $Session -eq 'orbit' -and -not $Hosted) {
            $run = Get-ChildItem -LiteralPath (Join-Path (Get-Loc Staging) 'full-game') -Directory -Filter "*-$Name" -ErrorAction SilentlyContinue |
                Sort-Object Name | Select-Object -Last 1
            if ($python -and $run) {
                $watch = @('-I', (Join-Path $Setup 'd1-postgame-watch.py'), $run.FullName, (Join-Path $run.FullName 'boot'), (Get-Loc Fixtures), '0')
                Start-Process -FilePath $python -WindowStyle Hidden -ArgumentList @($watch | ForEach-Object { ConvertTo-D1ProcessArg $_ }) `
                    -RedirectStandardError (Join-Path $run.FullName 'postgame-watch.err.log') | Out-Null
            }
            else { Write-Warning 'The screens after A Guardian Rises will stay empty: no Python or no run folder for the post-game watch.' }
        }
        # d1-full-game.ps1 returns once the boot is started: hosted, wait here for the relay's answer (ready, or the refusal) before the session is over.
        if ($code -eq 0) { Exit-Session 0 ($D1RelayReadySeconds + $D1EmulatorLineSeconds + 120) } else { Exit-Session $code }
    }
    finally { Remove-Item -LiteralPath $gen -Force -ErrorAction SilentlyContinue }   # read once at the start: nothing is left in the repository
}

# -- mission1: d1-agr-run.ps1 and the post-game watch ----------------------------------------------
$profileKnobs = Read-EmulatorKnobs $profilePath
# d1-agr-run.ps1 quotes every path it hands to a child process (ConvertTo-D1ProcessArg), so a folder with a blank in its path
# works as it is. Where the drive has 8.3 short names the short name is still used (the D1_* location variables the lab's path
# resolver reads first, and this repository's scripts); where it has none the long path is passed on unchanged.
function Get-ShortPath([string]$Path) {
    if ($Path -notmatch '\s') { return $Path }
    try {
        $fso = New-Object -ComObject Scripting.FileSystemObject
        if (Test-Path -LiteralPath $Path -PathType Container) { $short = $fso.GetFolder($Path).ShortPath }
        elseif (Test-Path -LiteralPath $Path -PathType Leaf) { $short = $fso.GetFile($Path).ShortPath }
        else { $short = Join-Path (Get-ShortPath (Split-Path $Path)) (Split-Path $Path -Leaf) }
        if ($short -match '\s') { return $Path }   # no 8.3 name on this drive
        $short
    }
    catch { $Path }   # no COM (not Windows), or the path is gone: the long path, quoted by the callee
}
foreach ($pair in @(@('Fixtures', 'D1_FIXTURES'), @('Staging', 'D1_STAGING'), @('Workspace', 'D1_WORKSPACE'))) {
    if ($pair[0] -eq 'Workspace' -and (Test-D1TesterMode) -and -not (Test-D1PathSet Workspace)) { continue }   # tester mode has no lab workspace
    $full = Get-Loc $pair[0]
    $short = Get-ShortPath $full
    if ($short -ne $full) { Set-Item -Path "env:$($pair[1])" -Value $short }
}
$SetupRun = Get-ShortPath $Setup
$Fix = Get-Loc Fixtures
$S = Get-Loc Staging
$mission = Join-Path $Fix 'mission'
# The Tower (tester release) is the hosted tower session's schedule: A Guardian Rises skipped to its completion, then the post-game
# screens, with the steps held while a slice loads (#625). Mission 1 is played by hand.
$steps = Join-Path $mission $(if ($missionTower) { 'lab-agr-quick-only-steps.txt' } else { 'agr-steps-hand-played.txt' })
# Never serve 308/3391 (social-space ban) or 305/3389 (patrol ban); see docs/UNLOCK-FLAGS.md.
$unlock = '98,419,440,834,2668,5021,5998,6029,433,2539,2549,3558,3587,3520,3527,3531,3533,3534,3535,3536,3544,3568,3594,3595,2669,2670,1761'
# Prebuilt servers (D1_SERVER_BIN, tester mode) hold d1-oracle too; else the lab workspace's build.
$serverBin = Get-D1ServerBin
$exeSuffix = if (($PSVersionTable.PSEdition -eq 'Desktop') -or $IsWindows) { '.exe' } else { '' }
$oracle = if ($serverBin) { Join-Path $serverBin "d1-oracle$exeSuffix" } else { Get-Loc Workspace 'd1-server\target\release\d1-oracle.exe' }
$V = Join-Path $Fix 'vendor'
# The Tower after A Guardian Rises (activity 165, and 0): the same all-areas list as in an orbit session. Every other row of the
# table is the fixtures' own. d1-agr-run.ps1 already serves D1_AH_SENSOR_AUTHORITY=3,1,0.
$planned = @()
$towerTable = New-D1TowerTable '--world-table' 'world-table-tower.txt'
$worldTable = if ($towerTable) { Get-ShortPath $towerTable } else { Join-Path $mission 'world-table-tower.txt' }
$extra = @(
    "D1_AH_WORLD_TABLE=$worldTable",
    'D1_AH_WORLD_PERIOD_MS=33.333333',
    'D1_AH_SENSE_SCHEMAS=1:0x80800357,2:0x808005D9,3:0x80800830,4:0x80800387,8:0x80802068,0xC:0x80802C30,0xE:0x80802884,0x13:0x80800F32,0x16:0x80803167,0x18:0x8080048A,0x19:0x808010CB,0x1A:0x808029A9,0x1B:0x8080077E,0x1C:0x808005C3,0x25:0x8080228D,0x27:0x80802B18,0x3F:0x8080315E',
    "D1_PROFILE_PUSH_FILE=$S\profile-push.bin",
    "D1_INACTIVITY_MS=$(if ($noIdleKick) { [int]::MaxValue } else { 86400000 })",
    "D1_AH_SENSOR_CACHE=$S\sensor-cache",
    # #317 The activity host encodes the mission's 36 step lists before the game can start. Through the client's own codec that is
    # about 12 s each, so the first start (no cache yet) took 7 minutes and more. The native encoder writes the same 78 frames in
    # seconds. The host's other messages go through it too, as they already do for orbit and tower (full-game.env).
    'D1_RSAT_NATIVE=1'
)
# The story and quest knobs of the Orbit session (full-game.env). The responder acts on them only with a player store (D1_STORE).
$extra += @('D1_QUEST_STARTER=1', 'D1_QUEST_VALUES=1', 'D1_BOUNTY_COUNTS=1', 'D1_STORY_FRONTIER=1', 'D1_PROFILE_UNLOCKS=1')
if ($noIdleKick) { $extra += "D1_SOCIAL_INACTIVITY_MS=$([int]::MaxValue)" }
if ($ascendToLight) { $extra += 'D1_ASCEND_TO_LIGHT=1' }
if ($statusFilePath) { $extra += "D1_DISCORD_STATUS_FILE=$statusFilePath" }
# The cache pays through the responder's store control file. Keep a fresh
# tutorial run independent of the player's Orbit inventory.
if (!$Hosted -and $Session -eq 'mission1') {
    $tutorialRun = Join-Path $S $Name
    $tutorialStore = Join-Path $tutorialRun 'tutorial-store'
    $extra += @('D1_STORE=1', 'D1_REWARDS=1', "D1_STORE_DIR=$tutorialStore", "D1_STORE_CONTROL=$tutorialRun\store-control.txt")
}
if ($missionTower) { $extra += 'D1_AH_HOLD_STEPS_IN_SLICE_LOAD=1' }   # as the hosted tower session (#625)
if (Test-Path -LiteralPath $oracle) {
    $extra += @("D1_ACCOUNT_FILE=$V\account-currencies.bin", "D1_ACCOUNT_PUSH_FILE=$S\account-push.bin",
        "D1_VENDOR_SALES=$V\vendor-sales.tsv", "D1_VENDOR_PROFILE_OBJ=$V\vendor-profile.obj",
        "D1_VENDOR_ITEM_TEMPLATE=$V\vendor-item-template.obj", 'D1_VENDOR_ACCOUNT_SLOTS=308:869:25000,309:873:500,310:4548:200',
        "D1_ORACLE=$oracle")
}
$agr = @($pwsh, '-NoProfile', '-File', (Join-Path $SetupRun 'd1-agr-run.ps1'), '-Name', $Name, '-Minutes', "$Minutes",
    '-UnlockFlags', $unlock, '-Extra', ($extra -join ','), '-Steps', $steps, '-HostTimeoutSeconds', '1800')
if ($Hosted) {
    # d1-agr-run.ps1 quotes every argument with ConvertTo-D1ProcessArg; keep the 8.3 name when available.
    $agr += @('-Hosted', '-RelayKeyFile', (Get-ShortPath $relay.KeyFile), '-RelayInstallId', $relay.InstallId, '-RelaySession', $relay.Session)
    if ($ItemsPort -gt 0) { $agr += @('-RelayItemsPort', "$ItemsPort") }   # the relay client's --items-port (Start-D1ContainedBoot.ps1)
    if ($Activity -gt 0) { $agr += @('-RelayActivity', "$Activity") }   # the relay client's --activity (Start-D1ContainedBoot.ps1)
    if ($relay.Release) { $agr += @('-RelayRelease', $relay.Release) }
}
# Settings "Frame rate above 30": the 60 Hz engine clock patch instead of d1-lab-served.ps1's default (the stock 30 Hz one).
$fps60 = ($own['D1_LAUNCHER_FPS60'] -and $own['D1_LAUNCHER_FPS60'] -ne '0') -or $nativeRun
if ($fps60) { $agr += @('-ClientPatch', (Join-Path $Repo 'ps4\patches\CUSA00219-56578-lab-orbit-60hz.xml')) }
if (-not $Hosted) { $agr += '-LocalContained' }   # This PC changes nothing in Windows: the boot's -LocalContained
if (Test-D1TesterMode) { $agr += '-NoAutoSkip' }   # tester sessions: cutscenes play and the player skips (the lab keeps auto-skipping)
$watch = @($pwsh, '-NoProfile', '-File', (Join-Path $SetupRun 'd1-agr-postgame-watch.ps1'), '-Name', $Name)

if (!$Hosted -and $Session -eq 'mission1') {
    $watchPython = Join-Path $Repo 'bin\python\python.exe'
    if (!(Test-Path -LiteralPath $watchPython)) { $watchPython = (Get-Command python -CommandType Application -ErrorAction Stop).Source }
    $watch += @('-StorePython', $watchPython, '-StoreControl', (Join-Path $tutorialRun 'store-control.txt'))
}

# The emulator's knobs: the profile's, then the settings' (an empty value unsets).
$env_ = [ordered]@{}
foreach ($e in $profileKnobs.GetEnumerator()) { $env_[$e.Key] = $e.Value }
# #474 Discord presence: the emulator and servers use the same default or settings override (an empty value disables the file).
$env_['D1_DISCORD_STATUS_FILE'] = $statusFilePath
foreach ($e in $knobs.GetEnumerator()) { $env_[$e.Key] = $e.Value }
# The tester terms are accepted: the play trace, in the session's folder (d1-agr-run.ps1 makes it before the boot starts the emulator).
if ($PlayTrace) { $env_['D1_PLAYTRACE'] = Join-Path (Get-Loc Staging) "$Name\playtrace.txt" }

if ($DryRun) {
    'session mission1 (A Guardian Rises, hand-played)'
    if ($Activity -gt 0) { "activity $Activity ($activityName): the relay client gets --activity $Activity" }
    if ($hostedTower) { 'the Tower on hosted servers: Mission 1''s start; the relay session is tower (the hosted set plays Mission 1, then goes on to the Tower)' }
    elseif ($missionTower) { 'the Tower on This PC: Mission 1''s start; the post-game watch publishes the rewards screens and CONTINUE goes to the Tower' }
    'emulator environment (profile ' + (Split-Path $profilePath -Leaf) + ', then the settings; empty = unset):'
    $env_.GetEnumerator() | ForEach-Object { '  {0,-26} {1}' -f $_.Key, $(if ($_.Value -eq '') { '(unset)' } else { $_.Value }) }
    if ($Hosted) { "hosted servers: d1-relay.exe client --url (hidden) --key-file $($relay.KeyFile) --install-id $($relay.InstallId) --release `"$($relay.Release)`" --session $($relay.Session)$(if ($Activity -gt 0) { " --activity $Activity" })$(if ($ItemsPort -gt 0) { " --items-port $ItemsPort" }) (started by d1-lab-served.ps1 instead of the servers; the secret is not printed)" }
    "would remove before the start: $S\profile-push.bin, .item, .soid, $S\ah-control.txt, $S\account-push.bin"
    if ($Hosted) { 'post-game screens: not started (the hosted servers run their own copy)' } else { Show-Command 'background, hidden: the post-game screens' $watch }
    Show-Command 'waits for "in gameplay (112)"' $agr
    $planned
    'inputs:'
    $inputs = @(@('schedule', $steps), @('world table', (Join-Path $mission 'world-table-tower.txt')), @('d1-agr-run.ps1', $agr[3]), @('post-game watch', $watch[3]))
    foreach ($i in $inputs) { '  {0,-8} {1}: {2}' -f $(if (Test-Path -LiteralPath $i[1]) { 'ok' } else { 'MISSING' }), $i[0], $i[1] }
    '  {0,-8} d1-oracle (vendor purchases): {1}' -f $(if (Test-Path -LiteralPath $oracle) { 'ok' } else { 'absent' }), $oracle
    exit 0
}

foreach ($f in $steps, (Join-Path $mission 'world-table-tower.txt')) {
    if (-not (Test-Path -LiteralPath $f -PathType Leaf)) { throw "Missing $f" }
}
New-Item -ItemType Directory -Force (Join-Path $S 'sensor-cache') | Out-Null
foreach ($f in 'profile-push.bin', 'profile-push.item', 'profile-push.soid', 'ah-control.txt', 'account-push.bin') {
    Remove-Item -LiteralPath (Join-Path $S $f) -Force -ErrorAction SilentlyContinue
}
foreach ($e in $env_.GetEnumerator()) {
    if ($e.Value -eq '') { Remove-Item -Path "env:$($e.Key)" -ErrorAction SilentlyContinue } else { Set-Item -Path "env:$($e.Key)" -Value $e.Value }
}
# Beside the session, hidden: the post-game pushes. It waits for this run's host log by name. Hosted servers run their own
# copy beside the servers, so none starts here.
if (-not $Hosted) {
    Start-Process -FilePath $watch[0] -WindowStyle Hidden -ArgumentList @($watch[1..($watch.Count - 1)] | ForEach-Object { ConvertTo-D1ProcessArg $_ }) | Out-Null
}
& $agr[0] $agr[1..($agr.Count - 1)]
Exit-Session $LASTEXITCODE
