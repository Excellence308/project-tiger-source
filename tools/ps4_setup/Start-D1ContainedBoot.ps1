param(
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z0-9_-]{1,64}$')][string]$Name,
    [string]$Build = '',
    # The lab workspace (D1_WORKSPACE); empty in tester mode (D1_GAME set), which has no workspace.
    [string]$Repo = '',
    [string]$Emulator = (& "$PSScriptRoot\D1Paths.ps1" ShadPS4 'shadPS4.exe'),
    [string]$HostsList = (Join-Path $PSScriptRoot 'd1-hosts.txt'),
    [string]$Distro = 'Ubuntu-24.04',
    [string]$ServerScript = (Join-Path $PSScriptRoot 'wsl-servers-loopback.sh'),
    [int]$Minutes = 8,  # 0 = no limit: the run ends when the emulator ends or OUT\stop appears
    [int]$TitleDelaySeconds = 60,
    [int]$TitleTaps = 3,
    [int]$TapIntervalSeconds = 12,
    [string]$TitleKey = 'NumPad2',
    # bootflow:profile_setup is the local first-run wizard (screen bounds, brightness, subtitles).
    # It advances only on confirm, and left alone the client halts with a hitch. While the emulator
    # log says the client is in that state, tap $TitleKey every $WizardIntervalSeconds, at most
    # $WizardTaps times. Ignored with -OperatorInput.
    [int]$WizardTaps = 15,
    [int]$WizardIntervalSeconds = 4,
    # bootflow:start is where "PRESS X TO PLAY" waits for a press (run gh42: over 6 minutes there until a
    # key was pressed, then bootflow:platform_signin). A slow first boot (shader compile) reaches it after
    # the timed taps are spent. Once the log has said the client is in that state for $StartGraceSeconds
    # without leaving it, tap $TitleKey every $TapIntervalSeconds, at most $StartTaps times per run
    # (0 = never). Ignored with -OperatorInput. When a parameter is not passed, $env:D1_BOOT_START_TAPS /
    # $env:D1_BOOT_START_GRACE set its default; a non-integer value is ignored and noted in input.log.
    [int]$StartTaps = 6,
    [int]$StartGraceSeconds = 5,
    # character:signin is the character screen. The stall was not here (the game passed it by itself after
    # the title press); these taps are a bounded guard for flows that wait at the character screen. Once
    # the log has said the client is in that state for $CharacterGraceSeconds without leaving it, tap
    # $TitleKey every $TapIntervalSeconds, at most $CharacterTaps times per run, not per visit (0 = never).
    # Ignored with -OperatorInput. When a parameter is not passed, $env:D1_BOOT_CHARACTER_TAPS /
    # $env:D1_BOOT_CHARACTER_GRACE set its default (d1-full-game.ps1 forwards no tap parameters; a flow
    # that drives the character screen sets D1_BOOT_CHARACTER_TAPS=0). A non-integer value is ignored and
    # noted in input.log.
    [int]$CharacterTaps = 3,
    [int]$CharacterGraceSeconds = 20,
    [string]$Manifest = '',
    # Explicit, address-specific client patch (synthetic). Never applied by default.
    [string]$ClientPatch = '',
    [switch]$OperatorInput,
    # By default each virtual tap first brings the emulator window to the foreground and is then
    # sent as real keyboard input: the emulator ignores keys posted to an unfocused window, so the
    # profile_setup wizard never saw them. -NoForeground restores the posted-message-only taps.
    [switch]$NoForeground,
    # Extra responder knobs for this run, as KEY=VALUE (lab mode). They override the canonical set
    # below and are recorded in server-environment.txt with it.
    [string[]]$ExtraServerEnv = @(),
    # Lab mode: also run d1-activity-host on <LabIp>:4110 and point BAP messages 7/17 at it (the
    # rung-30 deliverable; see capture-rig/run-boot.sh for why the three values must agree).
    [switch]$ActivityHost,
    [string]$Activity = '',
    [switch]$AllowUnredirected,
    # The isolated "D1 Lab" adapter address from d1-lab-net.cmd (the game rejects a loopback-only
    # transport). Empty = the original loopback setup.
    [ValidateSet('', '10.77.0.2')][string]$LabIp = '',
    # The run's evidence folder (must not exist yet). Empty = cfw-staging\contained-boot\<utc>-<Name>.
    [string]$OutDir = '',
    # With -LabIp: the folder the Windows servers are started from. Empty = the workspace's
    # d1-server\target\release (d1-full-game.ps1 passes a per-run snapshot of the binaries).
    [string]$ServerBin = '',
    # A file of D1_KEY=VALUE lines (blank lines and # comments skipped), applied before
    # -ExtraServerEnv. An empty VALUE unsets the knob. Avoids passing long lists through -File.
    [string]$ServerEnvFile = '',
    # With -LabIp: start the servers only. They run until a file named `stop` appears in the
    # output folder or -Minutes pass. Containment is checked as for a full boot.
    [switch]$NoEmulator,
    # With -LabIp: start the emulator only, against servers already listening on <LabIp>:443
    # (for example from a -NoEmulator run). Containment is checked as for a full boot.
    [switch]$NoServers,
    # With -LabIp: hosted servers. Start d1-relay client (from -ServerBin) instead of the servers; it carries the game's
    # traffic to the hosted servers at -RelayUrl. The tester key is read by the relay from -RelayKeyFile (never
    # passed, printed or logged here). Set by d1-full-game.ps1 from the launcher's D1_SERVERS=hosted.
    # The relay's address is not a parameter: it is read from the environment variable D1_LAUNCHER_RELAY_URL (and removed from it at
    # once), so it is on no command line but d1-relay's own, and in no log or receipt.
    [switch]$Hosted,
    # With -LabIp, local servers: use the emulator's contained network when it carries one (no adapter, hosts or firewall set up in
    # Windows), as hosted play does. An older emulator, and Wine, keep the lab network. The launcher passes it for This PC.
    [switch]$LocalContained,
    [string]$RelayKeyFile = '',
    [string]$RelayInstallId = '',
    [string]$RelayRelease = '',
    # The session (orbit, mission1 or tower): the relay's --session, the same value as Start-D1Session.ps1's -Session.
    [ValidateSet('', 'orbit', 'mission1', 'tower', 'together')][string]$RelaySession = '',
    # A story mission, strike or raid (its 56578 index) for the hosted set to play: the relay client's --activity. Only with -RelaySession mission1.
    [ValidateRange(0, 65535)][int]$RelayActivity = 0,
    # A local port (the launcher's choice) for the relay client's --items-port: the item manager of Our servers. 0 = off. Needs -Hosted.
    # The result (the port, 'none' or 'cannot-bind') is written to relay-items.txt in the run folder once the relay is ready.
    [ValidateRange(0, 65535)][int]$RelayItemsPort = 0,
    # How long the emulator has to write its "D1 contained network: ..." line (hosted servers with a contained-network emulator). Tests shorten it.
    # Not 30: the emulator writes its log in 4 KiB blocks and flushes it only when a block fills, and the line is logged while
    # libSceNet registers, before any game code runs. A start with a warm pipeline cache can keep it in memory past 30 s (two
    # 0.1.6 reports, each log exactly 20480 bytes when the boot stopped the emulator). Waiting longer lets no traffic out: until the
    # line, the game has not run.
    [ValidateRange(1, 600)][int]$ContainedLineSeconds = 120,
    # An emulator that is alive but has opened no window after this long is not stopped: one line says so in launcher.log and on the console.
    [ValidateRange(1, 86400)][int]$NoWindowSeconds = 120,
    # The hosts file the redirect check reads (default: Windows' own). Tests point it at a stand-in.
    [string]$SystemHosts = "$env:SystemRoot\System32\drivers\etc\hosts"
)
$ErrorActionPreference = 'Stop'
# Hosted servers: the relay's address comes in the environment (D1_LAUNCHER_RELAY_URL, set by tools/launcher/Start-D1Session.ps1) and is
# taken out of it here, before anything is started, so neither the relay (it gets --url), the servers nor the emulator inherit it.
# D1_LAUNCHER_STATUS_FILE is the session script's wait for the outcome of this start: ready, a refusal's status word below, or failed (first write wins).
$RelayUrl = ''
if ($Hosted) { $RelayUrl = [string]$env:D1_LAUNCHER_RELAY_URL }
Remove-Item -Path env:D1_LAUNCHER_RELAY_URL -ErrorAction SilentlyContinue
# Friends play on a friend's PC (d1-link): 'host' or 'join', from Start-D1Session.ps1. The code is taken out here too: only d1-link gets it.
$friends = [string]$env:D1_LAUNCHER_FRIENDS; $friendsDir = [string]$env:D1_LAUNCHER_FRIENDS_DIR; $friendsRelease = [string]$env:D1_LAUNCHER_FRIENDS_RELEASE
$linkCode = [string]$env:D1_LAUNCHER_LINK_CODE
$servePid = [int]$env:D1_LAUNCHER_SERVE_PID
Remove-Item -Path env:D1_LAUNCHER_FRIENDS, env:D1_LAUNCHER_LINK_CODE, env:D1_LAUNCHER_SERVE_PID -ErrorAction SilentlyContinue
$FriendsPortOffset = 22000   # free of 80 and 443, which moved are 20080 and 20443, and of the ports Get-D1ServerPorts hands out
$statusFile = [string]$env:D1_LAUNCHER_STATUS_FILE
Remove-Item -Path env:D1_LAUNCHER_STATUS_FILE -ErrorAction SilentlyContinue
# Exact message -> status word (case-sensitive match through the table's own comparer).
$D1RefusalStatus = New-Object 'Collections.Generic.Dictionary[string,string]' ([StringComparer]::Ordinal)
$D1RefusalStatus['Hosted servers: d1-relay: refused: server full'] = 'server-full'
$D1RefusalStatus['Hosted servers: d1-relay: refused: unknown key'] = 'unknown-key'
function Write-D1Status([string]$Text) {
    if (-not $statusFile) { return }
    try {
        Remove-Item -LiteralPath "$statusFile.waiting" -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $statusFile) { return }
        $tmp = "$statusFile.$PID.tmp"
        [IO.File]::WriteAllText($tmp, $Text + "`n")
        Move-Item -LiteralPath $tmp -Destination $statusFile -ErrorAction Stop
    } catch { Remove-Item -LiteralPath "$statusFile.$PID.tmp" -Force -ErrorAction SilentlyContinue }
}
# What happened to the emulator, in the run's boot folder as emulator-exit.log: line 1 "started <UTC time> pid=<n>" right after the start,
# line 2 "exited <UTC time> pid=<n> after=<s>s code=<decimal> hex=0x<8 hex digits> window=<yes|no> meaning=<text or ->" as soon as it ended
# (also when this script stopped it: meaning=stopped by the session). code=? hex=? when the code could not be read
# (meaning=the exit code could not be read: never 0 or "closed normally").
# The text of an exit code is the Windows status the loader or the runtime reports; any code not in the table has no text ('-').
function Get-D1ExitHex([int]$Code) { '{0:X8}' -f [BitConverter]::ToUInt32([BitConverter]::GetBytes($Code), 0) }
function Get-D1EmulatorExitMeaning([int]$Code) {
    switch (Get-D1ExitHex $Code) {
        'C0000135' { 'a DLL is missing' }
        'C000007B' { 'a damaged or wrong-architecture DLL' }
        'C0000142' { 'a DLL failed to start' }
        'C0000005' { 'crashed (access violation)' }
        'C000001D' { 'the game ended itself after a fatal error, or the processor lacks an instruction the emulator needs' }
        'C0000409' { 'stopped itself after an internal error' }
        'C0000374' { 'crashed (heap corruption)' }
        '40010004' { 'ended by Windows or another program' }
        'C000013A' { 'closed from the console' }
        '00000000' { 'closed normally' }
        '00000001' { 'ended with an error' }
        default { '-' }
    }
}
# $Code is $null when the exit code could not be read.
function Format-D1EmulatorExitLine([int]$ProcessId, [DateTime]$StartedUtc, [DateTime]$EndedUtc, [object]$Code, [bool]$Window, [bool]$ByTheSession) {
    $after = [int][Math]::Max(0, [Math]::Round(($EndedUtc - $StartedUtc).TotalSeconds))
    $known = $null -ne $Code
    $meaning = if ($ByTheSession) { if ($script:EmuTimeLimit) { 'stopped by the session at its time limit' } else { 'stopped by the session' } } elseif (-not $known) { 'the exit code could not be read' } else { Get-D1EmulatorExitMeaning ([int]$Code) }
    "exited $($EndedUtc.ToUniversalTime().ToString('o')) pid=$ProcessId after=${after}s code=$(if ($known) { [int]$Code } else { '?' }) hex=$(if ($known) { '0x' + (Get-D1ExitHex ([int]$Code)) } else { '?' }) window=$(if ($Window) { 'yes' } else { 'no' }) meaning=$meaning"
}
# The refusal's text for an emulator that ended before it opened a window (it is the first line of boot-refused.txt; d1-agr-run.ps1
# recognises it by its first words, "The game's emulator ").
# The start's deadline while the emulator prepares its graphics: 30 s from now when it worked since the last look (at least 1 s of
# processor time, or at least 20 reads: on a cold disk it mostly waits), never later than the limit; otherwise the deadline it had.
function Get-D1BusyDeadline([datetime]$Deadline, [datetime]$Limit, [datetime]$Now, [double]$CpuSeconds, [long]$Reads = 0) {
    if ($CpuSeconds -lt 1 -and $Reads -lt 20) { return $Deadline }
    $next = $Now.AddSeconds(30)
    if ($next -gt $Limit) { $next = $Limit }
    if ($next -gt $Deadline) { return $next }
    $Deadline
}
# The emulator's read calls so far (kernel32 GetProcessIoCounters on the handle the script holds); -1 when they cannot be read.
# Wine and Proton do not count them (they fail or answer zeros).
function Get-D1ProcessReads([Diagnostics.Process]$Process) {
    try {
        if (-not ('D1.Io' -as [type])) { Add-Type -Namespace D1 -Name Io -MemberDefinition '[DllImport("kernel32.dll")] public static extern bool GetProcessIoCounters(IntPtr process, ulong[] counters);' }
        $c = [ulong[]]::new(6)   # IO_COUNTERS: the read, write and other operations, then the bytes of each
        if ([D1.Io]::GetProcessIoCounters($Process.Handle, $c)) { return [long]$c[0] }
    } catch { }
    -1L
}
# The reads that count for one look. Without a read count (Wine) the emulator's log still growing stands for reading.
function Get-D1ReadsSince([long]$Reads, [long]$ReadsSeen, [long]$LogLength, [long]$LogSeen) {
    if ($Reads -gt 0) { return $Reads - $ReadsSeen }
    if ($LogLength -gt $LogSeen) { return 20 }
    0
}
function Get-D1EmulatorEndedText([int]$Seconds, [object]$Code) {
    if ($null -eq $Code) { return "The game's emulator closed $Seconds s after it started (its exit code could not be read). It did not open a window." }
    $m = Get-D1EmulatorExitMeaning ([int]$Code)
    "The game's emulator closed $Seconds s after it started (exit code 0x$(Get-D1ExitHex ([int]$Code))$(if ($m -ne '-') { ": $m" })). It did not open a window."
}
$script:EmuExitLog = $null; $script:EmuStartedUtc = $null; $script:EmuWindowSeen = $false
$script:EmuExitWritten = $false; $script:EmuStoppedByUs = $false; $script:EmuTimeLimit = $false; $script:EmuExitInfo = $null
# Notes whether the emulator has a window yet (a polled fact: a window that opens and closes between two polls is not seen).
function Update-D1EmulatorWindow {
    if ($script:EmuWindowSeen -or -not $emu) { return }
    try { if (-not $emu.HasExited) { $emu.Refresh(); if ($emu.MainWindowHandle -ne [IntPtr]::Zero) { $script:EmuWindowSeen = $true } } } catch { }
}
# Writes line 2 once, when the emulator has ended; does nothing while it runs or before it started.
function Write-D1EmulatorExit {
    if ($script:EmuExitWritten -or -not $emu -or -not $script:EmuExitLog) { return }
    try {
        if (-not $emu.HasExited) { return }
        $script:EmuExitWritten = $true
        $ended = try { $emu.ExitTime.ToUniversalTime() } catch { [DateTime]::UtcNow }
        # Its own try: an exit code that cannot be read is said so, never taken for 0.
        $code = $null
        # (A failing property read can also come back as $null with an error record, and [int]$null is 0: test for it.)
        try { $raw = $emu.ExitCode; $code = $(if ($null -eq $raw) { $null } else { [int]$raw }) } catch { $code = $null }
        [IO.File]::AppendAllText($script:EmuExitLog, (Format-D1EmulatorExitLine $emu.Id $script:EmuStartedUtc $ended $code $script:EmuWindowSeen $script:EmuStoppedByUs) + "`n")
        $script:EmuExitInfo = [ordered]@{ seconds = [int][Math]::Max(0, [Math]::Round(($ended - $script:EmuStartedUtc).TotalSeconds)); code = $code
            hex = $(if ($null -ne $code) { "0x$(Get-D1ExitHex $code)" } else { '?' }); windowSeen = $script:EmuWindowSeen; stoppedByTheSession = $script:EmuStoppedByUs
            meaning = $(if ($script:EmuStoppedByUs) { if ($script:EmuTimeLimit) { 'stopped by the session at its time limit' } else { 'stopped by the session' } } elseif ($null -eq $code) { 'the exit code could not be read' } else { Get-D1EmulatorExitMeaning $code }) }
    } catch { }
}
# Every refusal (a "Refusing ..." throw, a missing input, a failed setup step) is also written, as plain text, to
# boot-refused.txt beside the run's boot\ folder (the run folder d1-full-game.ps1 makes; the output folder itself
# when -OutDir is not given). The launcher reads that file, because boot.err can stay empty when this process is
# stopped early. `break` keeps the error and the exit code exactly as they were.
trap {
    # Record the refusal before cleanup, which can block waiting for the emulator or a server to stop.
    try {
        $refusedDir = if ($OutDir) { Split-Path $OutDir -Parent } elseif ($out -and (Test-Path -LiteralPath $out -PathType Container)) { $out } else { $null }
        if ($refusedDir -and (Test-Path -LiteralPath $refusedDir -PathType Container)) {
            [IO.File]::AppendAllText((Join-Path $refusedDir 'boot-refused.txt'), "$($_.Exception.Message)`r`n")
        }
    } catch { }
    # Whatever this script started is stopped by its exact process id on every failure path, before the status is written (the
    # Microsoft Store PowerShell starts programs outside the launcher's job, so nobody else will): the emulator, then the relay or servers.
    # Only for hosted starts: local and lab runs keep the trap they always had.
    $stopped = @()
    try { if ($Hosted -and $emu -and -not $emu.HasExited) { $script:EmuStoppedByUs = $true; Stop-Process -Id $emu.Id -Force -ErrorAction SilentlyContinue; $emu.WaitForExit(15000) | Out-Null; $stopped += $emu.Id } } catch { }
    try { Write-D1EmulatorExit } catch { }   # an emulator that ended before this script did (stopped just above or on its own) is recorded on every failure path
    try {
        foreach ($sp in @($winServers)) { if ($Hosted -and $sp -and -not $sp.HasExited) { Stop-Process -Id $sp.Id -Force -ErrorAction SilentlyContinue; $sp.WaitForExit(10000) | Out-Null; $stopped += $sp.Id } }
        if ($stopped.Count -and $out -and (Test-Path -LiteralPath $out -PathType Container) -and -not (Test-Path -LiteralPath (Join-Path $out 'servers-stopped.txt'))) {
            "stopped $([DateTime]::UtcNow.ToString('o')): $($stopped -join ' ') alive= how=stopped by its pid after a failure" | Set-Content -LiteralPath (Join-Path $out 'servers-stopped.txt')
        }
    } catch { }
    # The relay's exact refusals that have an exit code of their own (the table below; Start-D1Session.ps1 maps each status word to its
    # code: server-full 75, unknown-key 76). Any other failure is 'failed' and keeps its code and text.
    try { $st = $D1RefusalStatus[$_.Exception.Message]; Write-D1Status $(if ($st) { $st } else { 'failed' }) } catch { }
    break
}
if ($NoEmulator -and $NoServers) { throw '-NoEmulator and -NoServers exclude each other' }
if ($Hosted -and -not $LabIp) { throw '-Hosted needs -LabIp (the relay listens on the lab address)' }
if ($Hosted -and -not $RelayUrl) { throw 'Hosted servers: no relay address set.' }
# A plain ws:// relay address is for this PC's own loopback address only; wss:// is as before. The grammar is the launcher's (d1l::parseLocalRelay),
# d1-relay's url_allowed and Start-D1Session.ps1's: host exactly 127.0.0.1, localhost or [::1]; an optional :port of 1 to 5 digits, 1 to 65535;
# then nothing or a path starting with /; printable ASCII, no blanks, quotes or backslash; at most 512 bytes. The address is never echoed.
function Test-D1PlainWsAllowed([string]$Url) {
    if ($Url.Length -gt 512 -or $Url -cmatch '[^\x21-\x7E]' -or $Url -match '["''`\\]') { return $false }
    if ($Url -notmatch '^(?i)ws://(127\.0\.0\.1|localhost|\[::1\])(?::([0-9]{1,5}))?(/.*)?$') { return $false }
    -not ($Matches[2] -and ([int]$Matches[2] -lt 1 -or [int]$Matches[2] -gt 65535))
}
if ($Hosted -and $RelayUrl -match '^(?i)ws://' -and -not (Test-D1PlainWsAllowed $RelayUrl)) { throw 'Hosted servers: a plain ws:// relay address must be 127.0.0.1, localhost or [::1].' }
if ($RelayActivity -gt 0 -and (-not $Hosted -or $RelaySession -ne 'mission1')) { throw '-RelayActivity needs -Hosted and -RelaySession mission1' }
if ($RelayItemsPort -gt 0 -and -not $Hosted) { throw '-RelayItemsPort needs -Hosted' }
if ($friends -and (-not $friendsDir -or $NoServers -or $NoEmulator -ne ($friends -eq 'serve') -or ($Hosted -ne ($friends -eq 'join')))) { throw 'Playing with friends needs a start from the launcher.' }
if ($Hosted -and ($NoServers -or -not $RelayKeyFile -or -not $RelayInstallId -or -not $RelaySession)) { throw '-Hosted needs -RelayKeyFile, -RelayInstallId and -RelaySession, and excludes -NoServers' }
if (($NoEmulator -or $NoServers -or $ServerBin) -and -not $LabIp) { throw '-NoEmulator, -NoServers and -ServerBin need -LabIp (the Windows servers)' }
if ($ServerEnvFile) {
    $fromFile = @(Get-Content -LiteralPath $ServerEnvFile | Where-Object { $_.Trim() -and -not $_.TrimStart().StartsWith('#') })
    $ExtraServerEnv = $fromFile + @($ExtraServerEnv)
}
# The default of a tap parameter from the environment: Value is $default when the parameter was
# passed, the variable is unset, or it is not an integer (then Note says so, for input.log).
function Resolve-D1EnvInt([int]$default, [bool]$passed, [string]$name, [string]$envValue) {
    $r = @{ Value = $default; Note = $null }
    if ($passed -or [string]::IsNullOrEmpty($envValue)) { return $r }
    $n = 0
    if ([int]::TryParse($envValue.Trim(), [Globalization.NumberStyles]::Integer, [Globalization.CultureInfo]::InvariantCulture, [ref]$n) -and $n -ge 0) { $r.Value = $n }
    else { $r.Note = "ignored $name='$envValue' (not a non-negative integer); using $default" }
    $r
}
$envNotes = @()
$resolved = Resolve-D1EnvInt $CharacterTaps $PSBoundParameters.ContainsKey('CharacterTaps') 'D1_BOOT_CHARACTER_TAPS' $env:D1_BOOT_CHARACTER_TAPS
$CharacterTaps = $resolved.Value; if ($resolved.Note) { $envNotes += $resolved.Note }
$resolved = Resolve-D1EnvInt $CharacterGraceSeconds $PSBoundParameters.ContainsKey('CharacterGraceSeconds') 'D1_BOOT_CHARACTER_GRACE' $env:D1_BOOT_CHARACTER_GRACE
$CharacterGraceSeconds = $resolved.Value; if ($resolved.Note) { $envNotes += $resolved.Note }
$resolved = Resolve-D1EnvInt $StartTaps $PSBoundParameters.ContainsKey('StartTaps') 'D1_BOOT_START_TAPS' $env:D1_BOOT_START_TAPS
$StartTaps = $resolved.Value; if ($resolved.Note) { $envNotes += $resolved.Note }
$resolved = Resolve-D1EnvInt $StartGraceSeconds $PSBoundParameters.ContainsKey('StartGraceSeconds') 'D1_BOOT_START_GRACE' $env:D1_BOOT_START_GRACE
$StartGraceSeconds = $resolved.Value; if ($resolved.Note) { $envNotes += $resolved.Note }
# A contained Windows boot of the selected build: shadPS4 on Windows, the existing servers in WSL
# bound to loopback. Containment is checked first and the run refuses on any failure: the exact
# emulator has an enabled outbound block on every profile, all firewall profiles are on, and the
# hosts redirects are applied. No client patch is passed and automatic patch loading is disabled
# (-i): patches are address-specific. Evidence stays in private staging.

. "$PSScriptRoot\D1Paths.ps1"
. "$PSScriptRoot\D1Sfo.ps1"
. "$PSScriptRoot\D1ClientPatch.ps1"
$Tester = (-not $Repo) -and (Test-D1TesterMode)
if (-not $Repo -and -not $Tester) { $Repo = Get-D1Path Workspace }
# Prebuilt servers (D1_SERVER_BIN) are used unless -ServerBin names a folder.
if (-not $ServerBin) { $preset = Get-D1ServerBin; if ($preset) { $ServerBin = $preset } }

# The lab's self-signed server certificate, written as PEM (the formats `openssl req -x509 -newkey rsa:2048
# -nodes` wrote: a CERTIFICATE block, and an unencrypted PKCS#8 PRIVATE KEY block) from pwsh itself, so no
# Git openssl is needed. Returns $true when written. Only when this runtime cannot (no ExportPkcs8PrivateKeyPem,
# before .NET 7) does the caller fall back to Git's openssl.
function New-D1LabCertificate([string]$CertPath, [string]$KeyPath, [string[]]$DnsNames, [int]$Days = 2) {
    try {
        $rsa = [Security.Cryptography.RSA]::Create(2048)
        $dn = [Security.Cryptography.X509Certificates.X500DistinguishedName]::new("CN=$($DnsNames[0])")
        $req = [Security.Cryptography.X509Certificates.CertificateRequest]::new($dn, $rsa,
            [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1)
        $san = [Security.Cryptography.X509Certificates.SubjectAlternativeNameBuilder]::new()
        foreach ($n in $DnsNames) { $san.AddDnsName($n) }
        $req.CertificateExtensions.Add($san.Build())
        $req.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509BasicConstraintsExtension]::new($true, $false, 0, $true))
        $req.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509SubjectKeyIdentifierExtension]::new($req.PublicKey, $false))
        $cert = $req.CreateSelfSigned([DateTimeOffset]::UtcNow.AddMinutes(-5), [DateTimeOffset]::UtcNow.AddDays($Days))
        [IO.File]::WriteAllText($CertPath, $cert.ExportCertificatePem() + "`n")
        [IO.File]::WriteAllText($KeyPath, $rsa.ExportPkcs8PrivateKeyPem() + "`n")
        return $true
    } catch {
        Remove-Item -LiteralPath $CertPath, $KeyPath -Force -ErrorAction SilentlyContinue
        return $false
    }
}

function Linux([string]$p) { '/mnt/' + $p.Substring(0, 1).ToLowerInvariant() + ($p.Substring(2) -replace '\\', '/') }
if ($Tester) {
    # Tester mode: this repository's registry (or D1_BUILDS), the tester's own dump and the manifest file.
    $reg = Get-D1BuildRegistry
    $registryPath = $reg.Path; $registry = $reg.Registry
} else {
    $registryPath = (Get-Item -LiteralPath (Join-Path $Repo 'capture-rig\builds.json')).FullName
    $registry = Get-Content -LiteralPath $registryPath -Raw | ConvertFrom-Json
}
if ($registry.schema -ne 1) { throw 'Unsupported build registry schema' }
if (-not $Build) { $Build = if ($env:D1_BUILD) { $env:D1_BUILD } else { $registry.default } }
$entry = $registry.builds.$Build
if ($null -eq $entry) { throw "Unknown build: $Build" }
# A split dump (base folder + update folder, Resolve-D1Dump): the emulator is pointed at the BASE eboot.bin and overlays the update
# from <base>-UPDATE / <base>-patch; the pin and param.sfo checks read the update's files (the final executable).
$dumpInfo = if ($Tester) { Resolve-D1Dump (Get-D1Path Game) } else { $null }
$launch = if ($Tester) { Join-Path $(if ($dumpInfo.Base) { $dumpInfo.Base } else { Get-D1Path Game }) 'eboot.bin' } else { Join-Path $Repo $entry.launch }
$pinDir = if ($Tester -and $dumpInfo.EbootDir) { $dumpInfo.EbootDir } else { Split-Path $launch }
$pinEboot = Join-Path $pinDir 'eboot.bin'
if (-not $Manifest) { $Manifest = if ($Tester) { Get-D1ManifestPath } else { Join-Path $Repo $entry.manifest } }
$stamp = (Get-Date).ToUniversalTime().ToString('yyyyMMdd-HHmmss')
$out = if ($OutDir) { $OutDir } elseif ($Tester) { Join-Path (Get-D1Path Staging) "contained-boot\$stamp-$Name" } else { Join-Path $Repo "cfw-staging\contained-boot\$stamp-$Name" }
if (Test-Path -LiteralPath $out) { throw "Refusing existing output: $out" }
New-Item -ItemType Directory -Path $out | Out-Null
$checks = [ordered]@{}
function Check([string]$label, [bool]$ok, $detail) { $checks[$label] = [ordered]@{ pass = $ok; detail = $detail } }
# One line per step before the emulator starts, so a start that stops early shows where. Never throws; no paths, keys or addresses in the text.
function Write-D1BootProgress([string]$step) {
    try { Add-Content -LiteralPath (Join-Path $out 'boot-progress.log') -Value "$([DateTime]::UtcNow.ToString('o')) $step" -ErrorAction Stop } catch { }
}

# Wine on a Mac (CrossOver, Whisky, Wine on Apple Silicon): Wine's ntdll exports wine_get_host_version, whose sysname is "Darwin" on
# macOS; Wine also maps the Mac's root as drive Z:, where macOS keeps System\Library\CoreServices\SystemVersion.plist. Under Wine on a Mac
# a probe bind of 127.77.0.2 can succeed and the relay's own bind then fail ("cannot bind 127.77.0.2:20080: Bad device type (os error 66)",
# 0.1.15, Apple M4), so the probe is not trusted there. Asked once per run; $false when not under Wine.
function Test-D1WineMacHost {
    if ($null -ne $script:D1WineMac) { return $script:D1WineMac }
    $script:D1WineMac = $false
    if (-not (Test-D1Wine)) { return $false }
    try {
        if (-not ('D1Probe.WineHost' -as [type])) {
            Add-Type -Namespace D1Probe -Name WineHost -MemberDefinition @'
[System.Runtime.InteropServices.UnmanagedFunctionPointer(System.Runtime.InteropServices.CallingConvention.Cdecl)]
public delegate void HostVersion(out IntPtr sysname, out IntPtr release);
[DllImport("kernel32.dll", CharSet = CharSet.Ansi)] public static extern IntPtr GetModuleHandleA(string name);
[DllImport("kernel32.dll", CharSet = CharSet.Ansi)] public static extern IntPtr GetProcAddress(IntPtr module, string name);
public static string SysName() {
    IntPtr f = GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_host_version");
    if (f == IntPtr.Zero) return null;
    IntPtr s, r;
    ((HostVersion)Marshal.GetDelegateForFunctionPointer(f, typeof(HostVersion)))(out s, out r);
    return s == IntPtr.Zero ? null : Marshal.PtrToStringAnsi(s);
}
'@
        }
        $script:D1WineMac = ([D1Probe.WineHost]::SysName() -eq 'Darwin')
    } catch { }
    if (-not $script:D1WineMac) {
        $script:D1WineMac = [bool](Test-Path -LiteralPath 'Z:\System\Library\CoreServices\SystemVersion.plist' -ErrorAction SilentlyContinue)
    }
    [bool]$script:D1WineMac
}
# Hosted servers on the contained network bind 127.77.0.2. Windows and Linux carry all of 127.0.0.0/8; macOS carries only 127.0.0.1 until an
# alias is added, so under CrossOver (Wine) on a Mac the relay stopped with "cannot bind 127.77.0.2:20080: OS Error 10049". Bind once and
# release before anything starts. Returns the host address to use: $Address, or 127.0.0.1 when $Address can't be bound and the emulator
# accepts it ($LoopbackOk: it carries D1_NET_HOST_PORTS and so limits the guest to the relay's ports). Otherwise it refuses with the
# one-line fix. The address is a parameter only so an offline test can inject one.
function Assert-D1ContainedHostBindable([string]$Address = '127.77.0.2', [bool]$LoopbackOk = $false) {
    $err = $null
    $l = $null
    try {
        $l = New-Object System.Net.Sockets.TcpListener ([System.Net.IPAddress]::Parse($Address)), 0
        $l.Start()
    } catch { $err = $_.Exception.Message } finally { if ($l) { try { $l.Stop() } catch { } } }
    # Under Wine on a Mac the probe can pass where the relay's real bind fails: only 127.0.0.1 is trusted there.
    if ($null -eq $err -and $Address -ne '127.0.0.1' -and (Test-D1WineMacHost)) { $err = 'Wine on macOS: only 127.0.0.1 is on the loopback' }
    if ($null -eq $err) { return $Address }
    if ($LoopbackOk) { return '127.0.0.1' }
    if (Test-D1Wine) {
        throw "Refusing: this Mac carries only 127.0.0.1 on its loopback, so Our servers' address $Address can't be used. In macOS Terminal (outside CrossOver/Wine) run once: sudo ifconfig lo0 alias $Address up  - then start again (repeat after each restart of the Mac). Or use the native macOS route: macos/d1-mac.sh (see macos/README.md)."
    }
    throw "Refusing: Our servers' address $Address can't be bound on this PC ($err). Check that no security program or network setting blocks the loopback address, then press Play again."
}
# The host ports the emulator lets the guest reach when the host side is 127.0.0.1 (D1_NET_HOST_PORTS): every role 0 (lab address) TCP
# port the relay listens on, ports below 1024 moved up by the low-port offset as the relay moves them. The role 0 list is
# Allowlist::standard() in ps4/d1-server/crates/d1-relay/src/ports.rs (tests/test_wine_loopback.py fails when they differ).
function Get-D1HostPortsList([int]$Offset) {
    $role0Tcp = 80, 443, 3075, 4110, 8080, 8788, 31315, 32556
    ($role0Tcp | ForEach-Object { if ($_ -lt 1024) { $_ + $Offset } else { $_ } }) -join ','
}
# The refusal for holders of 127.0.0.1 ports, and which holders still count once the relay has moved ports ("P=Q": P is the game's
# port, so a low one is held at P + the offset).
function Get-D1TakenRefusal($Taken) {
    "Refusing: server ports already in use on 127.0.0.1: $(@($Taken | ForEach-Object { Get-D1PortHolderText $_ }) -join ' '). Close the program named, or restart the PC, then press Play again. If you can't close it, use Our servers instead (Settings): they need none of these ports."
}
function Get-D1StillTaken($Taken, [string[]]$Moved, [int]$Offset) {
    $gone = @(foreach ($m in $Moved) { $p = [int]($m -split '=')[0]; if ($p -lt 1024) { $p + $Offset } else { $p } })
    @($Taken | Where-Object { $_.LocalPort -notin $gone })
}
# The emulator's side: set only for a loopback host side, and never let one be inherited otherwise (as D1_NET_LOW_PORT_OFFSET).
function Set-D1NetHostPortsEnv([string]$Ports) {
    if ($Ports) { $env:D1_NET_HOST_PORTS = $Ports }
    else { Remove-Item -Path env:D1_NET_HOST_PORTS -ErrorAction SilentlyContinue }
}
# -- containment ----------------------------------------------------------------------------------
$exe = (Get-Item -LiteralPath $Emulator).FullName
# Helpers only (the dot-sourced script runs nothing): the old network setup's block in the hosts file, and the plain words for a
# Windows without the adapter classes ("Invalid class").
. (Join-Path $PSScriptRoot 'd1-lab-net.ps1')
# Hosted servers (or -LocalContained, local servers) and an emulator that carries its own contained network (the ASCII string D1_NET_CONTAINED is in the exe): the
# emulator's network is the contained one (guest 10.77.0.2, host side 127.77.0.2, only the names of the hosts list resolve, everything
# else is refused inside the emulator), so there is no lab adapter, firewall block or hosts redirect to check. The emulator must then
# confirm that network in its log within $ContainedLineSeconds seconds, or it is stopped by its pid below. An older emulator, and every
# local run without -LocalContained, take the gates and addresses below as they always did.
$Contained = [bool](($Hosted -or ($LocalContained -and $LabIp -and -not (Test-D1Wine))) -and (Test-D1ContainedCapable $exe))
$ContainedHost = '127.77.0.2'
$HostPortsFallback = $false
# The emulator reads D1_NET_HOSTS as a narrow string: it needs a path of ASCII characters only (the path, or its 8.3 name).
if ($Contained) {
    $HostsFull = (Get-Item -LiteralPath $HostsList).FullName
    $HostsEnv = Get-D1AsciiPath $HostsFull
    if (-not $HostsEnv) { throw "Refusing: the contained network reads its hosts list ($HostsFull) through the emulator's narrow environment string, and that path has characters outside ASCII and no ASCII short name on this disk. Put the release in a folder with an ASCII-only path (or turn on 8.3 names for the drive)." }
}
# macOS lo0 carries only 127.0.0.1: when 127.77.0.2 can't be bound, an emulator that limits the guest to listed host ports
# (D1_NET_HOST_PORTS in its exe) takes 127.0.0.1; an older one gets the refusal naming the alias.
if ($Contained) {
    Write-D1BootProgress 'checking the contained host address'
    # Local servers have no 127.0.0.1 fallback: their loopback responder is already there.
    $ContainedHost = Assert-D1ContainedHostBindable $ContainedHost ($Hosted -and (Test-D1ContainedCapable $exe 'D1_NET_HOST_PORTS'))
    $HostPortsFallback = ($ContainedHost -eq '127.0.0.1')
}
# Where Windows reaches the servers: the contained host address, the lab address, or loopback.
$target = if ($Contained) { $ContainedHost } else { $(if ($LabIp) { $LabIp } else { '127.0.0.1' }) }
$OldNetworkSetup = $false
if ($Contained) {
    Check 'contained network: the emulator carries it (D1_NET_CONTAINED); no lab adapter, firewall block or hosts redirect is used' $true "guest $LabIp, host $ContainedHost"
    # The old network setup's redirects, still in the hosts file: not needed any more, and they can break other games' sign-in. Only said, never changed.
    $OldNetworkSetup = Test-D1HostsBlock $SystemHosts
    if ($OldNetworkSetup) {
        Write-D1BootProgress 'the old network setup is still in the hosts file (no longer needed)'
        Write-Host (Get-D1OldNetworkNotice)
    }
} else {
# The firewall block, the lab adapter and the hosts redirect are Windows-only: under Wine an emulator without its own contained network cannot be started.
if (Test-D1Wine) {
    if ($Hosted) { throw 'Refusing: this emulator build has no contained network, which Wine/Proton needs for our servers; update to the current tester release.' }
    throw 'Refusing: This PC servers need the Windows lab network, which Wine/Proton does not have; on Linux choose Our servers in Settings.'
}
# A Windows without the network classes these commands read says "Invalid class": the refusal then says what that means.
try {
$profiles = Get-NetFirewallProfile
Check 'all firewall profiles enabled' (@($profiles | Where-Object { -not $_.Enabled }).Count -eq 0) (@($profiles | ForEach-Object { "$($_.Name)=$($_.Enabled)" }) -join ' ')
$blocks = @(Get-NetFirewallRule -PolicyStore ActiveStore -Direction Outbound -Action Block -Enabled True -ErrorAction SilentlyContinue |
    Where-Object { $_.Profile -eq 'Any' -and (($_ | Get-NetFirewallApplicationFilter).Program -eq $exe) })
Check 'enabled outbound block for the exact emulator, all profiles' ($blocks.Count -ge 1) (@($blocks.DisplayName) -join '; ')
if ($LabIp) {
    $labAddr = Get-NetIPAddress -IPAddress $LabIp -AddressFamily IPv4 -ErrorAction SilentlyContinue
    $nic = if ($labAddr) { Get-NetAdapter -InterfaceIndex $labAddr.InterfaceIndex -IncludeHidden } else { $null }
    Check 'lab address on the virtual KM-TEST adapter' ([bool]$nic -and ($nic.ComponentID -eq '*msloop' -or $nic.InterfaceDescription -like 'Microsoft KM-TEST Loopback Adapter*')) ([ordered]@{ alias = $labAddr.InterfaceAlias; description = $nic.InterfaceDescription })
    $labRoutes = @(if ($labAddr) { Get-NetRoute -InterfaceIndex $labAddr.InterfaceIndex -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue })
    Check 'lab adapter has no default route' ($labRoutes.Count -eq 0) $labRoutes.Count
    $blockRanges = @(foreach ($b in $blocks) { ($b | Get-NetFirewallAddressFilter).RemoteAddress }) | Sort-Object -Unique
    $expectedRanges = @('0.0.0.0-10.76.255.255', '10.78.0.0-255.255.255.255', '::-ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff') | Sort-Object
    Check 'emulator block covers everything except 10.77.0.0/24' ((@($blockRanges) -join ',') -eq ($expectedRanges -join ',')) $blockRanges
}
$hostsText = Get-Content -LiteralPath $SystemHosts
$wanted = @(Get-Content -LiteralPath $HostsList | Where-Object { $_ -match '^\s*127\.0\.0\.1\s+(\S+)' } | ForEach-Object { ($_ -split '\s+')[1] })
$missing = @($wanted | Where-Object { $n = $_; -not ($hostsText | Where-Object { $_ -match "^\s*$([regex]::Escape($target))\s+$([regex]::Escape($n))\s*$" }) })
Check 'hosts redirects applied' ($missing.Count -eq 0 -or $AllowUnredirected) ([ordered]@{ wanted = $wanted.Count; missing = $missing; allowedBecauseFirewallBlocks = [bool]$AllowUnredirected })
foreach ($hostName in $wanted | Where-Object { $missing -notcontains $_ }) {
    $resolved = @(try { [Net.Dns]::GetHostAddresses($hostName) | ForEach-Object { $_.ToString() } } catch { 'UNRESOLVED' })
    if (@($resolved | Where-Object { $_ -ne $target -and $_ -ne '::1' }).Count) { Check "resolves to ${target}: $hostName" $false $resolved }
}
} catch {
    if (-not (Test-D1CimClassError $_.Exception.Message)) { throw }
    Write-D1BootProgress "the lab network could not be read: $($_.Exception.Message)"
    Check 'the lab network can be read on this Windows' $false (Get-D1NetworkErrorText $_.Exception.Message)
}
}
# shadPS4 0.19's -i also drops an explicit -p patch, so with -ClientPatch the emulator's automatic
# patch folder must be empty instead.
$autoPatches = @(Get-ChildItem -LiteralPath (Join-Path (Split-Path $exe) 'user\patches') -Recurse -File -ErrorAction SilentlyContinue)
Check 'emulator automatic patch folder empty' ($autoPatches.Count -eq 0) $autoPatches.Count
$running = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match '^shadps4$|^rpcs3$' })
Check 'no emulator already running' ($running.Count -eq 0 -or $friends -eq 'serve') (@($running.Id) -join ' ')

# -- inputs ---------------------------------------------------------------------------------------
if ($Tester -and $dumpInfo.Kind -eq 'update-only') { Check 'base folder found for the update' $false $dumpInfo.Error }
if ($Tester -and $dumpInfo.Kind -eq 'split' -and -not $dumpInfo.Conventional) { Check 'update folder named for the emulator' $false "$($dumpInfo.Note). $($dumpInfo.Fix)" }
$launchItem = Get-Item -LiteralPath $pinEboot
$launchSha = (Get-FileHash -LiteralPath $pinEboot).Hash.ToLowerInvariant()
$pinOk = (($launchItem.Length -eq $entry.launch_bytes -and $launchSha -eq $entry.launch_sha256) -or ($Tester -and $entry.eboot_sha256 -and $launchItem.Length -eq $entry.eboot_bytes -and $launchSha -eq $entry.eboot_sha256))
Check "launch executable is build $Build" $pinOk "$($launchItem.Length) $launchSha"
$sfo = Join-Path $pinDir 'sce_sys\param.sfo'
Check 'param.sfo beside the executable' (Test-Path -LiteralPath $sfo) $sfo
# The emulator skips a patch's byte lines when its AppVer differs from the loaded param.sfo's APP_VER (the update's,
# for a split dump). On the supported build only, pass a copy whose "01.00" entries carry the game's APP_VER (D1ClientPatch.ps1).
$clientPatchAppVer = $null
if ($ClientPatch -and $pinOk) {
    $adj = Resolve-D1ClientPatch $ClientPatch $sfo $out
    Check 'client patch prepared for the game APP_VER' $adj.Ok $adj.Error
    if ($adj.Ok) {
        Write-Host $adj.Message
        $clientPatchAppVer = [ordered]@{ appVer = $adj.AppVer; rewritten = $adj.Rewritten; entriesChanged = $adj.Changed }
        $ClientPatch = $adj.Path
    }
}
# Only servers on this PC read the manifest; hosted servers have their own.
if (-not $Hosted) {
    $manifestItem = Get-Item -LiteralPath $Manifest -ErrorAction SilentlyContinue
    $manifestSha = if ($manifestItem) { (Get-FileHash -LiteralPath $Manifest).Hash.ToLowerInvariant() } else { $null }
    $manifestPinned = $entry.manifest_sha256 -and $manifestSha -eq $entry.manifest_sha256 -and $manifestItem.Length -eq $entry.manifest_bytes
    Check 'served manifest matches the recorded build pin' $manifestPinned ([ordered]@{ path = $Manifest; sha256 = $manifestSha })
}

$receipt = [ordered]@{
    name = $Name; labIp = $(if ($LabIp) { $LabIp } else { $null }); build = $Build; build_label = $entry.build_label; addresses_valid = $entry.addresses_valid
    startedUtc = [DateTime]::UtcNow.ToString('o'); emulator = $exe
    emulatorSha256 = (Get-FileHash -LiteralPath $exe).Hash.ToLowerInvariant()
    launch = $launch; autoPatchesDisabled = (-not $ClientPatch); autoPatchFolderEmpty = ($autoPatches.Count -eq 0)
    clientPatch = if ($ClientPatch) { [ordered]@{ path = (Get-Item -LiteralPath $ClientPatch).FullName
        sha256 = (Get-FileHash -LiteralPath $ClientPatch).Hash.ToLowerInvariant(); synthetic = $true } } else { $null }
    clientPatchAppVer = $clientPatchAppVer
    input = if ($OperatorInput) { 'operator' } else { "virtual key $TitleKey x$TitleTaps after ${TitleDelaySeconds}s; up to $WizardTaps wizard taps every ${WizardIntervalSeconds}s while in profile_setup; up to $CharacterTaps character taps every ${TapIntervalSeconds}s once character:signin has lasted ${CharacterGraceSeconds}s; up to $StartTaps start taps every ${TapIntervalSeconds}s once bootflow:start has lasted ${StartGraceSeconds}s" }
    checks = $checks
    mode = if ($NoEmulator) { 'servers only' } elseif ($NoServers) { 'emulator only' } else { 'servers and emulator' }
}
# Hosted and contained starts: which network the emulator runs on (the contained one when its exe carries it, else the lab adapter's).
if ($OldNetworkSetup) { $receipt.oldNetworkSetupInHosts = $true }
if ($Hosted -or $Contained) { $receipt.network = if ($Contained) { [ordered]@{ kind = 'contained'; guest = $LabIp; host = $ContainedHost } } else { [ordered]@{ kind = 'lab adapter'; guest = $LabIp } } }
$failed = @($checks.Keys | Where-Object { -not $checks[$_].pass })
if ($failed.Count) {
    $receipt.refused = $failed
    $receipt | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $out 'receipt.json') -Encoding utf8
    throw "Refusing launch: $(@($failed | ForEach-Object { $d = $checks[$_].detail; if ($d -is [string] -and $d) { "$_ ($d)" } else { $_ } }) -join '; ')"
}

# -- servers --------------------------------------------------------------------------------------
# Loopback runs use the WSL servers (mirrored networking forwards 127.0.0.1). With -LabIp the same
# servers run natively on Windows: under mirrored networking Windows owns 10.77.0.2 itself, so a
# Windows client never reaches a WSL listener on that address.
$winServers = @()
function Stop-WinServers {
    foreach ($p in $winServers) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; $p.WaitForExit(10000) | Out-Null } }
    $alive = @($winServers | Where-Object { -not $_.HasExited } | ForEach-Object { $_.Id })
    "stopped $([DateTime]::UtcNow.ToString('o')): $(@($winServers.Id) -join ' ') alive=$($alive -join ' ')" |
        Set-Content -LiteralPath (Join-Path $out 'servers-stopped.txt')
}
# Starts one local server program (hidden, output in the two logs). When Windows refuses, those already started are stopped and the
# program is named.
function Start-D1Server([string]$Exe, [string[]]$Arguments, [string]$Log, [string]$ErrorLog) {
    try {
        Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden -RedirectStandardOutput $Log -RedirectStandardError $ErrorLog -ErrorAction Stop
    } catch {
        $name = Split-Path $Exe -Leaf; $why = $_.Exception.Message
        Stop-WinServers
        throw (Get-D1BlockedStartHint $name $why "$name could not start: $why" $_.Exception)
    }
}
# Starts d1-link (host or join) and waits until it is ready. Its last word when it fails is a sentence for the player.
function Start-D1Link([string[]]$Words) {
    Remove-Item -LiteralPath (Join-Path $friendsDir 'code.txt') -ErrorAction SilentlyContinue   # an earlier hosting's opens nothing
    $log = Join-Path $out 'link.log'
    $release = if ($friendsRelease) { $friendsRelease } else { 'dev' }
    $Words += '--identity', (Join-Path $friendsDir 'identity.txt'), '--name', $npid, '--release', $release
    if ($linkCode) { $env:D1_LINK_CODE = $linkCode }
    try { $p = Start-D1Server (Join-Path $bin 'd1-link.exe') @($Words | ForEach-Object { ConvertTo-D1ProcessArg $_ }) $log (Join-Path $out 'link.err.log') }
    finally { Remove-Item -Path env:D1_LINK_CODE -ErrorAction SilentlyContinue }
    $until = (Get-Date).AddSeconds(60)
    while ($true) {
        $lines = @(Get-Content -LiteralPath $log -ErrorAction SilentlyContinue)
        $why = @($lines | Where-Object { $_ -match '^d1-link: failed ' }) | Select-Object -First 1
        if (-not $why -and $lines -contains 'd1-link: ready') { break }
        if (-not $why -and $p.HasExited) { $why = 'the connection program ended' }
        if (-not $why -and (Get-Date) -gt $until) { $why = 'no connection was made in 60 seconds' }
        if ($why) {
            if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
            Stop-WinServers
            throw "Playing with friends: $($why -replace '^d1-link: failed ', '')"
        }
        Start-Sleep -Milliseconds 200
    }
    [pscustomobject]@{ Process = $p }
}
# Hosted servers: starts d1-relay client and waits for its ready line. Returns the relay's process and session id.
# On a refusal, a bind failure, an early exit or the timeout it stops the relay by its exact PID and throws the
# reason line from the relay's log (the relay never prints the tester key; only its own refusal lines are shown).
# Local servers check their ports before starting. For the hosted relay, its socket binds check
# for collisions on the addresses it uses, and the same listener scope check runs after startup.
# Wine or Proton's PowerShell has no NetTCPIP module (Get-NetTCPConnection, Get-NetUDPEndpoint). Without them the listener
# checks use .NET's IPGlobalProperties, which gives an address and a port but no owning process: OwningProcess is then $null, and
# every check that needs the owner says so in boot-progress.log (once per kind) and is skipped, never failed. Test-D1Cmdlet is the
# one place that asks whether a cmdlet exists (tests replace it).
function Test-D1Cmdlet([string]$Name) { [bool](Get-Command $Name -ErrorAction SilentlyContinue) }
function Write-D1Degrade([string]$Line) {
    if ($script:D1DegradeNoted -notcontains $Line) {
        $script:D1DegradeNoted = @($script:D1DegradeNoted) + $Line
        if (Get-Command Write-D1BootProgress -ErrorAction SilentlyContinue) { Write-D1BootProgress $Line }
    }
}
# Listening TCP sockets as objects with LocalAddress, LocalPort and OwningProcess. With -Owners and a known owner, only those
# processes' sockets; with the owner unknown, every listener (the caller then matches by address and port).
function Get-D1TcpListen([int[]]$Owners = $null) {
    if (Test-D1Cmdlet 'Get-NetTCPConnection') {
        # With WMI/CIM broken ("Cannot connect to CIM server. Not found") the cmdlet throws under $ErrorActionPreference = 'Stop'
        # whatever -ErrorAction says: any error falls back to the .NET listener list below.
        try {
            $all = @(Get-NetTCPConnection -State Listen -ErrorAction SilentlyContinue)
            if ($null -ne $Owners) { $all = @($all | Where-Object { $_.OwningProcess -in $Owners }) }
            return $all
        } catch {
            Write-D1Degrade 'CIM unavailable: TCP/UDP listeners read without their owning process'
        }
    } else {
        Write-D1Degrade 'no Get-NetTCPConnection (Wine): TCP listeners are read without their owning process'
    }
    try {
        @([System.Net.NetworkInformation.IPGlobalProperties]::GetIPGlobalProperties().GetActiveTcpListeners() |
            ForEach-Object { [pscustomobject]@{ LocalAddress = $_.Address.ToString(); LocalPort = [int]$_.Port; OwningProcess = $null } })
    } catch {
        Write-D1Degrade 'TCP listeners could not be read (Wine): the port check is skipped'
        @()
    }
}
function Get-D1UdpEndpoint([int[]]$Owners = $null) {
    if (Test-D1Cmdlet 'Get-NetUDPEndpoint') {
        try {
            $all = @(Get-NetUDPEndpoint -ErrorAction SilentlyContinue)
            if ($null -ne $Owners) { $all = @($all | Where-Object { $_.OwningProcess -in $Owners }) }
            return $all
        } catch {
            Write-D1Degrade 'CIM unavailable: TCP/UDP listeners read without their owning process'
            return @()
        }
    }
    Write-D1Degrade 'no Get-NetUDPEndpoint (Wine): UDP listeners are not checked'
    @()
}
# "127.0.0.1:8080 (held by steamwebhelper, pid 42)" for one listener: the owning process comes with Get-NetTCPConnection (Wine's
# fallback has none, so only the address and port are named then).
function Get-D1PortHolderText($Listener) {
    $owner = if ($Listener.OwningProcess) {
        $p = Get-Process -Id $Listener.OwningProcess -ErrorAction SilentlyContinue
        if ($p) { " (held by $($p.ProcessName), pid $($Listener.OwningProcess))" } else { " (held by pid $($Listener.OwningProcess))" }
    } else { '' }
    "$($Listener.LocalAddress):$($Listener.LocalPort)$owner"
}
# The voices follow the game language (as macos/voices.sh): the game opens only the packages the server lists, and $Manifest, the pinned list, names
# the neutral ones plus English. For another language its own list is built once, beside it. No packages of that language in this copy, or a
# failed build: $Manifest.
function Get-D1VoiceManifest([string]$Manifest, [string]$Language, [string]$Pkg, [string[]]$Packages) {
    $id = @{ '0' = 'jpn'; '2' = 'fr'; '3' = 'sp'; '4' = 'de'; '5' = 'it'; '17' = 'pt' }[$Language]
    if (-not $id -or -not $Packages) { return $Manifest }
    $out = $Manifest -replace '\.bin$', "-$id.bin"
    if ((Test-Path -LiteralPath $out) -and (Get-Item -LiteralPath $out).LastWriteTimeUtc -ge (Get-Item -LiteralPath $Manifest).LastWriteTimeUtc) { return $out }
    if (-not (Get-ChildItem -LiteralPath $Packages -Filter "*_${id}_*.pkg" -File | Select-Object -First 1)) {
        Write-Host 'voices: this copy of the game has none in the chosen language; they stay in English'
        return $Manifest
    }
    $dirs = @($Packages | ForEach-Object { '--dir', $_ })
    # --allow-overflow: as in d1-tester-setup.ps1 -MakeManifest
    try { & $Pkg @dirs manifest --lang $id --allow-overflow -o "$out.new" | Out-Null; $ok = $LASTEXITCODE -eq 0 } catch { $ok = $false }
    if (-not $ok) {
        Remove-Item -LiteralPath "$out.new" -Force -ErrorAction SilentlyContinue
        Write-Host 'voices: the package list could not be built; they stay in English'
        return $Manifest
    }
    Move-Item -LiteralPath "$out.new" -Destination $out -Force
    Write-Host "voices: $id"
    return $out
}

function Get-D1ServerPorts([int]$LowPortOffset, [bool]$Move, [int[]]$Busy) {
    # This PC: the host port of each of the game's server ports. With $Move (contained network, a game that reads D1_NET_MOVED_PORTS), one
    # another program holds goes to the first free 20000 + P % 10000 + 100*i, as d1-relay --move-taken-ports does. P is the game's own port,
    # so a moved one wins over the low-port offset. 8788 (the loadout editor's, which the game never dials) stays.
    $ports = @{}
    $moved = @(foreach ($p in 80, 443, 3075, 4110, 8080, 31313, 31315, 32556) {
        $ports[$p] = if ($p -lt 1024) { $p + $LowPortOffset } else { $p }
        if ($Move -and $ports[$p] -in $Busy) {
            $q = 1..20 | ForEach-Object { 20000 + ($p % 10000) + 100 * $_ } | Where-Object { $_ -notin $Busy } | Select-Object -First 1
            if ($q) { $ports[$p] = $q; "$p=$q" }
        }
    })
    [pscustomobject]@{ Host = $ports; Moved = $moved }
}
function Assert-D1ServerPortsFree([int]$LowPortOffset = 0, [int[]]$Ports = @(), [int]$Editor = 8788) {
    if (-not $Ports) { $all = (Get-D1ServerPorts $LowPortOffset $false @()).Host; $Ports = $all.Keys | Where-Object { $_ -ne 4110 } | ForEach-Object { $all[$_] } }
    $busy = @(Get-D1TcpListen | Where-Object { $_.LocalPort -in ($Ports + $Editor) })
    if (-not $busy.Count) { return }
    # Name the program holding each port: a player's own proxy or dev server on 8080 is fixed by closing it, and the message
    # has to say which program that is.
    $held = @($busy | ForEach-Object { Get-D1PortHolderText $_ })
    throw "Refusing: server ports already in use: $($held -join ' '). Close the program named, or restart the PC, then press Play again. If you can't close it, use Our servers instead (Settings): they need none of these ports."
}
function Get-D1ListenerScope([int[]]$ProcessIds, [string]$LabAddress, $Listen = $null, [switch]$AnyUdp) {
    # Whose socket is whose needs the NetTCPIP cmdlets; without them (Wine) the scope cannot be judged, so it is reported as not
    # checked and nothing is refused.
    if ($null -eq $Listen -and -not (Test-D1Cmdlet 'Get-NetTCPConnection')) {
        Write-D1Degrade 'listener scope not checked: no Get-NetTCPConnection (Wine) to say which listener belongs to the server'
        return [pscustomobject]@{ Lines = @('not checked: the owner of a listener is unknown on this system'); Outside = @() }
    }
    if ($null -eq $Listen) { $Listen = @(Get-D1TcpListen $ProcessIds) }
    $udp = @(Get-D1UdpEndpoint $ProcessIds)
    [pscustomobject]@{
        Lines = @($Listen | ForEach-Object { "tcp $($_.LocalAddress):$($_.LocalPort)" }) + @($udp | ForEach-Object { "udp $($_.LocalAddress):$($_.LocalPort)" })
        # 127.78.0.x: Play together, one address on this PC per fellow player (loopback as well).
        # -AnyUdp: the relay client's straight way to other players (D1_DIRECT) is a UDP socket of its own; TCP stays refused.
        Outside = @($Listen + @($udp | Where-Object { -not $AnyUdp }) | Where-Object { $_.LocalAddress -notin @('127.0.0.1', $LabAddress) -and $_.LocalAddress -notlike '127.78.0.*' })
    }
}
# Linux refuses ports below 1024 to an ordinary program, so under Wine or Proton the relay (--low-port-offset) and the emulator
# (D1_NET_LOW_PORT_OFFSET) move the game's ports 80 and 443 up by this much: 80 -> 20080, 443 -> 20443 on the contained host
# address. The one place the number is written; the game still sees 80 and 443, and the servers are not told.
function Get-D1LowPortOffset([switch]$Force) { if ($Force -or (Test-D1Wine)) { 20000 } else { 0 } }
# The emulator's side of it: set D1_NET_LOW_PORT_OFFSET for an offset above 0, and never let one be inherited otherwise.
function Set-D1NetLowPortEnv([int]$Offset) {
    if ($Offset -gt 0) { $env:D1_NET_LOW_PORT_OFFSET = [string]$Offset }
    else { Remove-Item -Path env:D1_NET_LOW_PORT_OFFSET -ErrorAction SilentlyContinue }
}
# The relay could not bind a port with "access denied" (10013). Under Wine or Proton, Linux lets an ordinary program use a port below
# 1024 only when the system allows it. On Windows another program or a port reservation holds the port. The reason says which, and
# what to do.
function Get-D1BindHint([string]$Reason, [bool]$Wine) {
    if ($Reason -notmatch '^d1-relay: cannot bind \S+:(\d+): .*(10013|denied)') { return $Reason }
    $port = [int]$Matches[1]
    if ($Wine) {
        if ($port -ge 1024) { return $Reason }
        return "$Reason. On Linux (Wine or Proton) a program may use ports below 1024 only when the system allows it: run " +
            "'sudo sysctl -w net.ipv4.ip_unprivileged_port_start=80' and play again (it lasts until a restart)"
    }
    return "$Reason. Another program or a Windows port reservation holds port $port (for port 80 often the Windows HTTP " +
        "service: 'netsh http show servicestate' lists it)"
}
# The relay's words for the contained host address. Normally the game's lab address is separate from loopback, and loopback carries
# only the emulator's shadNet 31313 and WebAPI 31315 (--loop-ports). In the 127.0.0.1 fallback (macOS) both roles share one address:
# role 0 already listens on 127.0.0.1:31315 (d1-responder's WebAPI on the lab address, the friendList service), so the emulator's own
# 127.0.0.1:31315 reaches that same service, and a role 1 listener on 31315 would be a second bind of the same address and port.
# Only 31313 is then a loopback port. D1_NET_HOST_PORTS applies to TCP and UDP in the emulator, so the list also covers UDP 3075.
function Get-D1RelayLabWords([string]$LabAddr) {
    $loop = if ($LabAddr -eq '127.0.0.1') { '31313' } else { '31313,31315' }
    @('--lab-addr', $LabAddr, '--loop-ports', $loop)
}
# The refusal for a release program Windows would not start. Access denied (5), a virus finding (225) or a policy (1260) at process
# start is a security program, Windows Security's Controlled folder access, or Smart App Control blocking the file, not a fault of
# the release. The code comes from the exception; Start-Process drops it and keeps only Windows' own text, which is compared in the
# language of this Windows (English words last). The first line is what the launcher's window shows (tools/launcher/src/hosted.cpp
# matches its start and refuses a line with a path), so Windows' text, which can name folders, goes on a second line.
# $Otherwise is the text for any other reason.
function Get-D1BlockedStartHint([string]$Name, [string]$Message, [string]$Otherwise = "Hosted servers: $Name could not start: $Message", $Exception = $null) {
    $codes = 5, 225, 1260
    $code = 0
    for ($e = $Exception; $e; $e = $e.InnerException) { if ($e -is [ComponentModel.Win32Exception] -and $e.NativeErrorCode -in $codes) { $code = $e.NativeErrorCode; break } }
    if (-not $code) { foreach ($c in $codes) { if ($Message.Contains([ComponentModel.Win32Exception]::new($c).Message.TrimEnd('.'))) { $code = $c; break } } }
    if (-not $code -and $Message -notmatch 'denied|blocked|virus|0x80070005|0xC0000022') { return $Otherwise }
    $sac = $null
    try { $sac = (Get-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy' -Name VerifiedAndReputablePolicyState -ErrorAction Stop).VerifiedAndReputablePolicyState } catch { }
    $who = if ($sac -eq 1) { 'Smart App Control is on and blocks programs without a known signature' }
           else { 'a security program (or Windows Security''s Controlled folder access) blocked it' }
    "Refusing: Windows would not start $Name$(if ($code) { " (Windows error $code)" }): $who. Allow the release folder in your security program (or restore $Name from its quarantine), then press Play again. Smart App Control can't allow single programs: if it is on, Windows Security > App & browser control > Smart App Control settings decides.`nWindows said: $Message"
}
# What the relay client said about the items stream (stdout, after `ready`): the port it listens on, 'none' (the server does not offer it) or
# 'cannot-bind' (the client could not bind the port). $null while it has said nothing. The last such line wins: a reconnect to a server that stopped offering items says so.
function Get-D1RelayItemsResult([string]$RunDir) {
    $f = Join-Path $RunDir 'relay.log'
    if (-not (Test-Path -LiteralPath $f)) { return $null }
    $last = @(Get-Content -LiteralPath $f -ErrorAction SilentlyContinue | Where-Object { $_ -match '^d1-relay: items (port=\d+|not offered|cannot bind)\s*$' }) | Select-Object -Last 1
    if (-not $last) { return $null }
    if ($last -match '^d1-relay: items port=(\d+)') { return $Matches[1] }
    if ($last -match 'cannot bind') { return 'cannot-bind' }
    'none'
}
# relay-items.txt in the run folder: exactly the port number, the word none or the word cannot-bind (the launcher reads it). Written only when it changes.
function Sync-D1RelayItems([string]$RunDir) {
    $v = Get-D1RelayItemsResult $RunDir
    if ($null -eq $v) { return $null }
    $f = Join-Path $RunDir 'relay-items.txt'
    $old = if (Test-Path -LiteralPath $f) { (Get-Content -LiteralPath $f -Raw -ErrorAction SilentlyContinue) } else { $null }
    if ($null -eq $old -or $old.Trim() -ne $v) { try { [IO.File]::WriteAllText($f, $v + "`n") } catch { } }   # the launcher may be reading it: the next round writes it
    $v
}
# The ports another program holds, which d1-relay --move-taken-ports opened elsewhere ("d1-relay: moved P=Q"): P=Q words.
function Get-D1MovedPorts([string[]]$Lines) {
    @(foreach ($l in $Lines) { if ($l -match '^d1-relay: moved (\d{1,5}=\d{1,5})\s*$') { $Matches[1] } })
}
# The emulator's side (and d1native's): set D1_NET_MOVED_PORTS for moved ports, and never let one be inherited otherwise.
function Set-D1NetMovedPortsEnv([string[]]$Moved) {
    if ($Moved) { $env:D1_NET_MOVED_PORTS = $Moved -join ',' }
    else { Remove-Item -Path env:D1_NET_MOVED_PORTS -ErrorAction SilentlyContinue }
}
function Start-D1Relay([string]$Exe, [string]$Url, [string]$KeyFile, [string]$InstallId, [string]$Release, [string]$Session, [string]$RunDir, [int]$TimeoutSeconds = 60, [string]$LabAddr = '', [int]$LowPortOffset = 0, [int]$Activity = 0, [int]$ItemsPort = 0, [bool]$MovePorts = $false) {
    function Format-RelayArg([string]$v) { ConvertTo-D1ProcessArg $v }   # one quoting rule (D1Paths.ps1)
    $D1TogetherUnsupported = "Our servers can't do Play together yet. Try again later."
    $shared = $Session -eq 'together'   # Our servers' shared set
    # The address $Url is on this command line and nowhere else. $LabAddr (the contained network's host side) is given only when the emulator has one.
    $relayWords = @('client', '--url', $Url, '--key-file', $KeyFile, '--install-id', $InstallId, '--release', $Release, '--session', $Session)
    if ($LabAddr) {
        # The contained game talks to the lab address. Only shadPS4's shadnet and WebAPI use host loopback.
        $relayWords += Get-D1RelayLabWords $LabAddr
    }
    if ($LowPortOffset -gt 0) { $relayWords += @('--low-port-offset', [string]$LowPortOffset) }
    if ($Activity -gt 0) { $relayWords += @('--activity', [string]$Activity) }
    if ($ItemsPort -gt 0) { $relayWords += @('--items-port', [string]$ItemsPort) }
    if ($MovePorts) { $relayWords += '--move-taken-ports' }
    $relayArgs = $relayWords | ForEach-Object { Format-RelayArg $_ }
    $outLog = Join-Path $RunDir 'relay.log'; $errLog = Join-Path $RunDir 'relay.err.log'
    # An answer left by an earlier start of this run folder is never this relay's: gone before the relay starts.
    Remove-Item -LiteralPath (Join-Path $RunDir 'relay-items.txt') -Force -ErrorAction SilentlyContinue
    # Windows can refuse to run the release's programs: a security program or Smart App Control blocks d1-relay.exe while it
    # loads, and Start-Process then fails with "Access is denied" (0.1.15, a tester's Windows 11 PC; the relay ended 0xC0000022).
    try {
        $p = Start-Process -FilePath $Exe -ArgumentList ($relayArgs -join ' ') -PassThru -WindowStyle Hidden `
            -RedirectStandardOutput $outLog -RedirectStandardError $errLog -ErrorAction Stop
    } catch {
        throw (Get-D1BlockedStartHint 'd1-relay.exe' $_.Exception.Message -Exception $_.Exception)
    }
    $p.Id | Set-Content -LiteralPath (Join-Path $RunDir 'relay.pid')
    function Read-RelayLines { @(foreach ($f in $outLog, $errLog) { if (Test-Path -LiteralPath $f) { Get-Content -LiteralPath $f -ErrorAction SilentlyContinue } }) }
    function Stop-Relay { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; $p.WaitForExit(10000) | Out-Null } }
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    $reason = $null
    $plainReason = $waiting = $false
    do {
        $lines = Read-RelayLines
        $ready = @($lines | Where-Object { $_ -match '^d1-relay: ready session=(\S+) slot=\d+\s*$' }) | Select-Object -First 1
        if ($ready) {
            # Play together: the relay says which address and Guardian name this tester has in the shared set, before `ready`. An older relay says nothing.
            $peer = $null
            if ($shared) {
                $peerLine = @($lines | Where-Object { $_ -match '^d1-relay: peer address=' }) | Select-Object -First 1
                if (-not $peerLine -or -not ($peerLine.Trim() -cmatch '^d1-relay: peer address=(10\.78\.0\.(?:[1-9]|[12][0-9]|3[0-2])) player=([A-Za-z0-9_-]{1,16})$')) { $reason = $D1TogetherUnsupported; $plainReason = $true; break }
                $peer = [pscustomobject]@{ Address = $Matches[1]; Player = $Matches[2] }
            }
            $null = $ready -match '^d1-relay: ready session=(\S+)'
            $relaySessionId = $Matches[1]
            [IO.File]::WriteAllText((Join-Path $RunDir 'relay-session.txt'), $relaySessionId + "`n")
            $moved = @(Get-D1MovedPorts $lines)
            foreach ($m in $moved) { $from, $to = $m -split '='; Write-Host "port $from is used by another program; Destiny uses $to instead" }
            if ($ItemsPort -gt 0) {
                # The items line follows `ready` at once; none within 2 s (this is on the start path; an older relay client prints no line) means none.
                $itemsDeadline = (Get-Date).AddSeconds(2)
                do { $items = Sync-D1RelayItems $RunDir; if ($null -ne $items) { break }; Start-Sleep -Milliseconds 100 } while ((Get-Date) -lt $itemsDeadline)
                if ($null -eq $items) { [IO.File]::WriteAllText((Join-Path $RunDir 'relay-items.txt'), "none`n") }
            }
            return [pscustomobject]@{ Process = $p; Session = $relaySessionId; Peer = $peer; Moved = $moved }
        }
        $bad = @($lines | Where-Object { $_ -match '^d1-relay: (refused: |cannot bind )' }) | Select-Object -First 1
        if ($bad) { $reason = $bad.Trim(); break }
        if ($p.HasExited) {
            $lines = Read-RelayLines   # whatever it wrote last
            $bad = @($lines | Where-Object { $_ -match '^d1-relay: (refused: |cannot bind )' }) | Select-Object -First 1
            $reason = if ($bad) { $bad.Trim() } else { "d1-relay exited with code $($p.ExitCode) before it was ready" }
            break
        }
        # Our servers don't answer (d1-relay goes on trying, and looks for a player's PC): no time limit while that is so, and one line about it.
        if (-not $waiting -and $lines -contains 'd1-relay: waiting') {
            $waiting = $true
            Write-Host "Our servers don't answer. You get in by yourself as soon as they, or another player's PC, can take you."
            if (Get-Command Write-D1BootProgress -ErrorAction SilentlyContinue) { Write-D1BootProgress 'waiting for our servers or a player''s PC' }
            if ($statusFile) { New-Item -ItemType File -Force "$statusFile.waiting" | Out-Null }
        }
        if (-not $waiting -and (Get-Date) -gt $deadline) { $reason = "d1-relay was not ready after $TimeoutSeconds s"; break }
        Start-Sleep -Milliseconds 200
    } while ($true)
    if ($shared -and $reason -ceq 'd1-relay: refused: unknown session') { $reason = $D1TogetherUnsupported; $plainReason = $true }
    $reason = Get-D1BindHint $reason (Test-D1Wine)
    Stop-Relay
    # The same record a local stop leaves (Stop-WinServers): what was stopped, and how.
    "stopped $([DateTime]::UtcNow.ToString('o')): $($p.Id) alive=$(@(if (-not $p.HasExited) { $p.Id }) -join ' ') how=stopped by its pid after: $reason" |
        Set-Content -LiteralPath (Join-Path $RunDir 'servers-stopped.txt')
    if ($plainReason) { throw $reason }
    throw "Hosted servers: $reason"
}
# Hosted servers on the contained network under Wine or Proton: ports 80 and 443 are listened on at +offset (0 elsewhere).
# Only an emulator that reads D1_NET_LOW_PORT_OFFSET (the name is in its exe) follows the move; an older one keeps the real
# ports, and Linux then needs the sysctl the relay's bind refusal names.
$LowPortOffset = if ($Contained) { Get-D1LowPortOffset } else { 0 }
$LowPortWhy = 'Wine found'
if ($Contained -and $NoServers) {
    # Emulator only: ports 80/443 are held by our own servers; take the ones they listen on.
    $moved = Get-D1LowPortOffset -Force
    $LowPortOffset = if (@(Get-D1TcpListen | Where-Object { $_.LocalAddress -eq $ContainedHost -and $_.LocalPort -eq (443 + $moved) }).Count) { $moved } else { 0 }
    $LowPortWhy = 'the running servers listen there'
} elseif ($Contained -and $LowPortOffset -eq 0) {
    # On Windows another program (often the system's HTTP service, pid 4) can hold port 80 or 443: move them as Wine does.
    $heldLow = @(Get-D1TcpListen | Where-Object { $_.LocalPort -in 80,443 })
    if ($heldLow.Count) { $LowPortOffset = Get-D1LowPortOffset -Force; $LowPortWhy = "held by another program: $(@($heldLow | ForEach-Object { Get-D1PortHolderText $_ }) -join ' ')" }
}
if ($LowPortOffset -gt 0 -and -not (Test-D1ContainedCapable $exe 'D1_NET_LOW_PORT_OFFSET')) {
    Write-D1BootProgress "$LowPortWhy, but this emulator cannot move ports 80/443: they are used as they are"
    $LowPortOffset = 0
}
if ($LowPortOffset -gt 0) { Write-D1BootProgress "${LowPortWhy}: ports 80/443 are moved +$LowPortOffset" }
# A port another program holds: the relay opens a free one instead, for a game that can be told (D1_NET_MOVED_PORTS in its exe).
if ($friends -and -not $Contained) { throw 'Playing with friends needs the contained network, which this version of the game does not have.' }
$MovePorts = [bool]($Contained -and (Test-D1ContainedCapable $exe 'D1_NET_MOVED_PORTS'))
$relayRun = $null
$taken = @()
$serverPorts = Get-D1ServerPorts $LowPortOffset $false @()   # This PC moves held ones below
$HostPorts = if ($Contained -and $HostPortsFallback) { Get-D1HostPortsList $LowPortOffset } else { '' }
if ($HostPorts) {
    Write-D1BootProgress "contained host 127.77.0.2 isn't available (macOS loopback): using 127.0.0.1 with ports $HostPorts"
    # The relay listens on 127.0.0.1 then: another program on those ports would take the game's connections.
    $hp = @($HostPorts -split "," | ForEach-Object { [int]$_ })
    $taken = @(Get-D1TcpListen | Where-Object { $_.LocalPort -in $hp -and $_.LocalAddress -in @('127.0.0.1', '0.0.0.0') })
    # With moving on, the relay says first which ports it left to their holders: the refusal comes after it started.
    if ($taken.Count -and -not $MovePorts) { throw (Get-D1TakenRefusal $taken) }
}
# The hosted launcher passes the tester's Guardian name as D1_PLAYER_NAME; unset or not a valid name: the default (D1Guardian).
# The emulator signs on with it (users.json) and the local responders are told it too (--npid): with D1_MP=1 only the
# responder's own npid keeps the knobs' identity and geared profile, and any other name gets a fresh, empty Guardian (no
# light, no emblem, no Director nodes; seen on our servers, 10 Dec 2026).
$npid = if ($env:D1_PLAYER_NAME -cmatch '^[A-Za-z0-9_-]{3,16}\z') { $env:D1_PLAYER_NAME } else { 'D1Guardian' }
if ($NoServers) {
    # Emulator only: the servers of an earlier -NoEmulator run must already be listening.
    $up = @(Get-D1TcpListen | Where-Object { $_.LocalAddress -eq $target -and $_.LocalPort -eq (443 + $LowPortOffset) })
    if (-not $up.Count) { throw "Refusing: -NoServers but nothing listens on ${target}:$(443 + $LowPortOffset) (start the servers first)" }
    $receipt.serverPids = @($up.OwningProcess | Where-Object { $null -ne $_ } | Sort-Object -Unique)
} elseif ($LabIp -and -not $Hosted) {
    if (-not $ServerBin -and -not $Repo) { throw 'Refusing: tester mode has no servers to start. Set D1_SERVER_BIN (or "server_bin" in paths.json) to the folder of the prebuilt servers, or pass -ServerBin.' }
    $bin = if ($ServerBin) { (Get-Item -LiteralPath $ServerBin).FullName } else { Join-Path $Repo 'd1-server\target\release' }
    $receipt.serverBin = $bin
    $labNames = @('signon.deadorbit.net', 'signon.gravityshavings.net', 'www1.signon.deadorbit.net', 'www1.signon.gravityshavings.net')
    if (-not (New-D1LabCertificate (Join-Path $out 'tls.crt') (Join-Path $out 'tls.key') $labNames)) {
        # Fallback only: a runtime without the PEM export methods uses Git's openssl when it is installed.
        $openssl = 'C:\Program Files\Git\mingw64\bin\openssl.exe'
        if (Test-Path -LiteralPath $openssl -PathType Leaf) {
            & $openssl req -x509 -newkey rsa:2048 -nodes -keyout (Join-Path $out 'tls.key') -out (Join-Path $out 'tls.crt') -days 2 `
                -subj '/CN=signon.deadorbit.net' `
                -addext "subjectAltName=$(($labNames | ForEach-Object { "DNS:$_" }) -join ',')" 2>$null
        }
    }
    if (-not (Test-Path -LiteralPath (Join-Path $out 'tls.key'))) { throw 'Lab certificate generation failed (pwsh 7.3 or newer writes it itself; older needs Git openssl)' }
    # Servers and emulator of one start only: a later emulator-only start would not know where they moved.
    $serverPorts = Get-D1ServerPorts $LowPortOffset ($MovePorts -and -not $NoEmulator) @((Get-D1TcpListen).LocalPort)
    if ($friends -in 'host', 'serve') { $serverPorts = Get-D1ServerPorts 0 $false @(); foreach ($p in @($serverPorts.Host.Keys)) { $serverPorts.Host[$p] = $p + $FriendsPortOffset } }
    $port = $serverPorts.Host
    foreach ($m in $serverPorts.Moved) { $from, $to = $m -split '='; Write-Host "port $from is used by another program; Destiny uses $to instead" }
    Assert-D1ServerPortsFree $LowPortOffset @($port.Keys | Where-Object { $_ -ne 4110 -or ($ActivityHost -and $MovePorts -and -not $NoEmulator) } | ForEach-Object { $port[$_] }) $(if ($friends -in 'host', 'serve') { 8788 + $FriendsPortOffset } else { 8788 })
    # The servers listen on $target (the lab address, or the contained network's host side); what they tell the game is $LabIp either way.
    # With ports 80/443 moved (contained network only) both responders are told; the game still dials 80 and 443.
    $portWords = @(if ($LowPortOffset -gt 0 -or $serverPorts.Moved -or $friends) { '--http-ports', "$($port[80]),$($port[8080]),$($port[31315]),$(if ($friends) { 8788 + $FriendsPortOffset } else { 8788 })", '--tls-ports', "$($port[443]),$($port[32556])" })
    if ($port[3075] -ne 3075) { $portWords += '--bap-port', "$($port[3075])" }
    # The canonical responder knobs (same as wsl-servers-loopback.sh), transport pointed at the lab.
    $serverEnv = [ordered]@{
        # Binaries may have been built in another checkout. Do not let their compiled-in
        # registry path or default build choose a different executable from this launch.
        D1_BUILDS = $registryPath; D1_BUILD = $Build
        D1_ACCOUNT_SOID = '0xD100000000000001'; D1_CHARACTER_SOID = '0xD100000000000101'; D1_503_SOID = '1'
        # The profile fixture is a serialised 01.29 profile object; other builds get the sparse
        # encoder's minimal profile (SOID + orbit destination) with their own instance checksum.
        D1_CHARACTER_LIFECYCLE = '1'
        D1_PROFILE_FILE = $(if ($Repo -and $Build -eq $registry.reference) { Join-Path $Repo 'capture-rig\profiles\profile-old-russia.bin' } else { '' })
        D1_PUSH_CHARACTER = '1'; D1_PUSH_FAMILY = '4,3'; D1_PUSH_AT = 'echo'; D1_PUSH_AFTER_206 = '1'; D1_ACTIVITY_HOST = '0'
        D1_IP = $LabIp; D1_BAP_IP = $LabIp; D1_CLIENT_IP = $LabIp; D1_MANIFEST_FILE = $Manifest
        D1_UPLOAD_DIR = (Join-Path $out 'uploads'); D1_CHARACTER_TRANSCRIPT_DIR = (Join-Path $out 'character-transcripts')
    }
    # Tester mode: the servers read the plain ELF unwrapped from the tester's dump (d1-tester-setup.ps1 -MakeManifest).
    if ($Tester) { $serverEnv['D1_EBOOT'] = Get-D1Path Elf }
    # Tester mode: the dump's packages\ folders for the d1-oracle calls the responder makes (a live equip's art, default
    # dyes and weapon stats, what a perk costs); d1-oracle's own default is the lab dump path. A split dump needs both, the
    # base first: with the base alone the item tables are the disc's, not the update's.
    if ($Tester) {
        $pk = @(@($(if ($dumpInfo.Base) { $dumpInfo.Base } else { Get-D1Path Game }), $dumpInfo.Update) | Where-Object { $_ } |
            ForEach-Object { Join-Path $_ 'packages' } | Where-Object { Test-Path -LiteralPath $_ })
        if ($pk) { $serverEnv['D1_PKGDIR'] = if ("$pk" -match ';') { $pk[-1] } else { $pk -join ';' } }  # a ";" in a folder's name: one folder
        $pkgTool = Join-Path $bin $(if ($IsWindows) { 'd1-pkg.exe' } else { 'd1-pkg' })
        $serverEnv['D1_MANIFEST_FILE'] = Get-D1VoiceManifest $Manifest $env:D1_LAUNCHER_LANGUAGE $pkgTool $pk
    }
    if ($ActivityHost) {
        $serverEnv['D1_ACTIVITY_HOST'] = '1'
        $serverEnv['D1_AH_HOST_TOKEN'] = '0xD1A0000000000001'
        $serverEnv['D1_AH_HOST_TEXT'] = 'd1ah-d1a0000000000001'
        $serverEnv['D1_AH_PORT'] = '4110'
        if ($Activity) { $serverEnv['D1_AH_ACTIVITY'] = $Activity }
    }
    foreach ($kv in $ExtraServerEnv) {
        if ($kv -notmatch '^(D1_[A-Z0-9_]+)=(.*)$') { throw "ExtraServerEnv entry is not D1_KEY=VALUE: $kv" }
        $serverEnv[$Matches[1]] = $Matches[2]
    }
    if ($friends -in 'host', 'serve') {
        # As the set of Our servers (ps4/hosting/d1-set-run, together): everybody in one world, each under their own name. The Guardians are kept
        # beside This PC's own, never in them.
        foreach ($kv in 'D1_STORE=1', "D1_STORE_DIR=$(Join-Path $friendsDir 'store')", 'D1_STORE_PLAYER=together-host', "D1_STORE_CONTROL=$(Join-Path $out 'store-control.txt')", 'D1_STORE_IMPORT=',
            'D1_MP=1', 'D1_MP_ONE_PLAYER=0', 'D1_AH_SHARED_INSTANCES=1', 'D1_AH_DISTINCT_HOST_IDS=1', 'D1_AH_PUBLIC_GROW=1', 'D1_SOCIAL=1', 'D1_SOCIAL_STOCK=0',
            'D1_CREATE_IF_NEW=1', "D1_CHARACTER_SELECT=$(if ($friends -eq 'serve') { 0 } else { 1 })", "D1_DISCORD_STATUS_QUERY=$(if ($friends -eq 'serve') { 1 })", 'D1_MM_MIN_PLAYERS=', 'D1_MM_START_WAIT_S=') {
            $k, $v = $kv -split '=', 2
            $serverEnv[$k] = $v
        }
        if ($friends -eq 'serve') { $serverEnv['D1_AH_GOES_ON'] = Join-Path $friendsDir 'store/.goes-on' }   # the mission goes on (docs/the-mission-goes-on.md)
        New-Item -ItemType Directory -Force (Join-Path $friendsDir 'store') | Out-Null
    }
    # An empty value UNSETS the knob. PowerShell 7.6 keeps a variable that Set-Item gives an empty
    # value, and a server reading an empty knob as a path or number fails (run fg1, 6 Nov 2026).
    foreach ($k in $serverEnv.Keys) {
        if ($serverEnv[$k] -eq '') { Remove-Item -Path "env:$k" -ErrorAction SilentlyContinue }
        else { Set-Item -Path "env:$k" -Value $serverEnv[$k] }
    }
    $serverEnv.GetEnumerator() | ForEach-Object { "$($_.Key)=$($_.Value)" } | Set-Content -LiteralPath (Join-Path $out 'server-environment.txt')
    # Quoted: Start-Process joins an argument list with blanks, and the run folder can have one (a user folder, no 8.3 name).
    $cert = @('--cert', (ConvertTo-D1ProcessArg (Join-Path $out 'tls.crt')), '--key', (ConvertTo-D1ProcessArg (Join-Path $out 'tls.key')))
    $shadnetArgs = @('--bind', "127.0.0.1:$($port[31313])")
    if ($serverEnv['D1_MP'] -eq '1') {
        # Each player its own identity, and a way for the responder to push an invitation to a player.
        $shadnetArgs += '--identity-mode', 'per-client', '--push-bind', '127.0.0.1:31316'
        $env:D1_SHADNET_PUSH = '127.0.0.1:31316'
    }
    # The emulator's own WebAPI (friend list) is configured on 127.0.0.1:31315. With D1_MP=1 the serving responder answers it too: the players'
    # sessions, invitations and presence must be where the games ask for each other's party. Otherwise a second responder does (below).
    $webApi = @(if ($env:D1_MP -eq '1') { '--webapi-bind', "127.0.0.1:$($port[31315])" })
    $winServers += Start-D1Server (Join-Path $bin 'shadnet-server.exe') $shadnetArgs (Join-Path $out 'shadnet.log') (Join-Path $out 'shadnet.err.log')
    $winServers += Start-D1Server (Join-Path $bin 'd1-responder.exe') (@('--bind', $target, '--npid', $(if ($friends) { 'together-host' } else { $npid })) + $portWords + $cert + $webApi) `
        (Join-Path $out 'responder.log') (Join-Path $out 'responder.err.log')
    $ahProc = $null
    if ($ActivityHost) {
        $ahArgs = @('serve', '--bind', "${target}:$($port[4110])")
        if ($Activity) { $ahArgs += @('--activity', (ConvertTo-D1ProcessArg $Activity)) }
        $ahProc = Start-D1Server (Join-Path $bin 'd1-activity-host.exe') $ahArgs (Join-Path $out 'activity-host.log') (Join-Path $out 'activity-host.err.log')
        $winServers += $ahProc
    }
    if (-not $webApi) {
        # The player store and its command file belong to the serving responder only: a second responder with D1_STORE would open the same record, poll the same control file
        # (taking the host's grants and checkpoints half the time) and overwrite the record at its next
        # save (integration review, 5 Nov, finding 2). The loopback responder starts without them.
        $primaryOnly = @('D1_STORE', 'D1_STORE_DIR', 'D1_STORE_PLAYER', 'D1_STORE_CONTROL', 'D1_REWARDS', 'D1_AH_PUBLIC_INSTANCES_FILE')
        $kept = @{}
        foreach ($k in $primaryOnly) {
            $v = [Environment]::GetEnvironmentVariable($k)
            if ($null -ne $v) { $kept[$k] = $v; Remove-Item -Path "env:$k" }
        }
        try {
            $winServers += Start-D1Server (Join-Path $bin 'd1-responder.exe') (@('--bind', '127.0.0.1', '--npid', $npid) + $portWords + $cert) `
                (Join-Path $out 'responder-loopback.log') (Join-Path $out 'responder-loopback.err.log')
        } finally {
            foreach ($k in $kept.Keys) { Set-Item -Path "env:$k" -Value $kept[$k] }
        }
    }
    # The client waits for each reply, and shows "Contacting Destiny Servers" when one is slow. At orbit
    # load the emulator takes every core, and at normal priority a trivial reply waited 0.9-1.4 s
    # (session toast-stock-b, notes/ps4-56578-new-guardian-2026-11-03.md). Above normal keeps the servers
    # ahead of the emulator's threads; they use little CPU themselves.
    foreach ($p in $winServers) { try { $p.PriorityClass = 'AboveNormal' } catch { } }
    # A first start (a new player store being seeded, a new server path being scanned) took longer
    # than 30 s (run fg2b, 6 Nov 2026); a normal start listens within a few seconds. With the F: disk
    # busy (another program's video checks, run agr27, 7 Nov 2026) the responder had not listened
    # after 90 s.
    # With an activity host, the game must not start before it listens: a cold host can finish its codec
    # setup after the client reaches the title screen, and pressing X then gives error Currant. The host
    # gets a longer deadline (a first start can be slow) and a progress line says why the start waits.
    # 600 s is a judgement, not a measurement: on the lab PC the host listened 6-8 s after the other servers
    # (runs 20261206-204407 and sa39), and a tester's first start on a slower disk can take minutes.
    $deadline = (Get-Date).AddSeconds($(if ($ActivityHost) { 600 } else { 240 }))
    $ahMessage = "The activity host did not start listening on ${target}:$($port[4110]); see $(Join-Path $out 'activity-host.log') and activity-host.err.log"
    $ahWaitNoted = $false
    # Without the NetTCPIP cmdlets (Wine) a listener's owner is unknown: readiness is then matched by address and port only.
    $ownersKnown = Test-D1Cmdlet 'Get-NetTCPConnection'
    if (-not $ownersKnown) { Write-D1Degrade 'server readiness matched by address and port only: the owner of a listener is unknown (Wine)' }
    do {
        Start-Sleep -Milliseconds 300
        $listen = @(Get-D1TcpListen @($winServers.Id))
        $ready = @($listen | Where-Object { $_.LocalAddress -eq $target -and $_.LocalPort -eq $port[443] }).Count -and
                 @($listen | Where-Object { $_.LocalAddress -eq '127.0.0.1' -and $_.LocalPort -eq $port[31313] }).Count
        if ($ActivityHost) {
            $ahListening = if ($ownersKnown) { $ahProc -and @($listen | Where-Object { $_.OwningProcess -eq $ahProc.Id -and $_.LocalAddress -eq $target -and $_.LocalPort -eq $port[4110] }).Count }
                           else { $ahProc -and @($listen | Where-Object { $_.LocalAddress -eq $target -and $_.LocalPort -eq $port[4110] }).Count }
            if ($ready -and -not $ahListening) {
                if (-not $ahWaitNoted) { 'waiting for the activity host to finish starting...'; $ahWaitNoted = $true }
                $ready = $false
            }
        }
        if ($ActivityHost -and $ahProc.HasExited) { Stop-WinServers; throw $ahMessage }
        if (@($winServers | Where-Object HasExited).Count) { Stop-WinServers; throw 'Windows servers did not become ready' }
        if ((Get-Date) -gt $deadline) {
            Stop-WinServers
            # Blame the activity host only when the other servers were up and it alone was missing.
            $othersUp = @($listen | Where-Object { $_.LocalAddress -eq $target -and $_.LocalPort -eq $port[443] }).Count -and
                        @($listen | Where-Object { $_.LocalAddress -eq '127.0.0.1' -and $_.LocalPort -eq $port[31313] }).Count
            if ($ActivityHost -and -not $ahListening -and $othersUp) { throw $ahMessage }
            throw 'Windows servers did not become ready'
        }
    } until ($ready)
    if ($ownersKnown) {
        $scope = Get-D1ListenerScope @($winServers.Id) $target $listen
    } else {
        Write-D1Degrade 'listener scope not checked: the owner of a listener is unknown (Wine)'
        $scope = [pscustomobject]@{ Lines = @('not checked: the owner of a listener is unknown on this system'); Outside = @() }
    }
    $scope.Lines | Set-Content -LiteralPath (Join-Path $out 'listeners.txt')
    $outside = $scope.Outside
    if ($outside.Count) { Stop-WinServers; throw "Refusing: a server listener is outside loopback/lab: $(@($outside | ForEach-Object { "$($_.LocalAddress):$($_.LocalPort)" }) -join ' ')" }
    'ready' | Set-Content -LiteralPath (Join-Path $out 'servers.ready')
    Write-D1BootProgress 'servers ready (local)'
} elseif (-not $Hosted) {
$linuxOut = Linux $out
$serverLog = Join-Path $out 'wsl-servers.console.log'
$server = Start-D1Server 'wsl.exe' @('-d', $Distro, '-u', 'root', '--', 'bash', (Linux $ServerScript), $linuxOut, (Linux $Manifest), $target) `
    $serverLog "$serverLog.err"
$deadline = (Get-Date).AddSeconds(45)
while (-not (Test-Path -LiteralPath (Join-Path $out 'servers.ready'))) {
    if ($server.HasExited -or (Get-Date) -gt $deadline) {
        New-Item -ItemType File -Path (Join-Path $out 'stop') -Force | Out-Null
        throw "Servers did not become ready; see $serverLog"
    }
    Start-Sleep -Milliseconds 250
}
Write-D1BootProgress 'servers ready (wsl)'
}
if ($friends -eq 'host') {
    # This PC's servers run already, at their ports +$FriendsPortOffset. A relay server of our own stands before them, d1-link before that one, and
    # this PC's game comes in through the relay like everybody else's: only so do the players see each other.
    $relayPort = 47710
    $friendsKeys = Join-Path $friendsDir 'keys.json'
    $RelayKeyFile = Join-Path $friendsDir 'key.txt'
    $winServers += (Start-D1Link @('host', '--relay-port', "$relayPort", '--keys', $friendsKeys, '--key-file', $RelayKeyFile, '--code-file', (Join-Path $friendsDir 'code.txt'))).Process
    $winServers += Start-D1Server (Join-Path $bin 'd1-relay.exe') (@('server', '--listen', "127.0.0.1:$relayPort", '--keys', $friendsKeys, '--set', "$target,127.0.0.1",
        '--target-port-offset', "$FriendsPortOffset") | ForEach-Object { ConvertTo-D1ProcessArg $_ }) (Join-Path $out 'relay-server.log') (Join-Path $out 'relay-server.err.log')
    for ($i = 0; $i -lt 50 -and -not @(Get-D1TcpListen | Where-Object { $_.LocalPort -eq $relayPort }).Count; $i++) { Start-Sleep -Milliseconds 200 }
    $RelayUrl = "ws://127.0.0.1:$relayPort/relay/v1"; $RelaySession = 'together'; $RelayRelease = $friendsRelease; $RelayInstallId = 'host'
}
if (-not $NoServers -and ($Hosted -or $friends -eq 'host')) {
    # Hosted servers: no local server starts here; the relay
    # listens on the lab address and on loopback for the emulator and carries the traffic to the hosted servers.
    $bin = if ($ServerBin) { (Get-Item -LiteralPath $ServerBin).FullName } elseif ($Repo) { Join-Path $Repo 'd1-server\target\release' } else { throw 'Refusing: tester mode has no relay to start. Set D1_SERVER_BIN (or "server_bin" in paths.json) to the folder of the prebuilt servers, or pass -ServerBin.' }
    $relayExe = Join-Path $bin 'd1-relay.exe'
    if (-not (Test-Path -LiteralPath $relayExe -PathType Leaf)) { throw 'Hosted servers: this release has no d1-relay.exe' }
    # The relay's inbound allow rule for this exact program (made by d1-lab-net.ps1, checked as d1-tester-setup.ps1 checks the
    # servers'): a setup from before the relay existed has none, and the first connection would wait on a Windows prompt.
    # The contained network listens on 127.77.0.2, which needs no inbound rule: the check is for the lab adapter's address only.
    if (-not $Contained) {
        . (Join-Path $PSScriptRoot 'd1-lab-net.ps1')
        if (@(Get-D1ServerFirewallProblems @(Get-D1ServerFirewallRules @((Get-Item -LiteralPath $relayExe).FullName)) @((Get-Item -LiteralPath $relayExe).FullName) $LabIp).Count) {
            throw 'Hosted servers: re-run setup (the relay has no firewall rule yet).'
        }
    }
    $receipt.serverBin = $bin
    if ($friends -eq 'join') { $winServers += (Start-D1Link @('join', '--port', '47711', '--key-file', $RelayKeyFile)).Process }
    # The relay's address is never written down (it is on d1-relay's own command line only).
    $receipt.hosted = [ordered]@{ relayUrl = '(hidden)'; release = $RelayRelease; session = $RelaySession }
    $relayRun = Start-D1Relay $relayExe $RelayUrl $RelayKeyFile $RelayInstallId $RelayRelease $RelaySession $out $D1RelayReadySeconds $(if ($Contained) { $ContainedHost } else { '' }) $LowPortOffset $RelayActivity $RelayItemsPort $MovePorts
    # The launcher told the game where the item manager will be (D1_ITEMS_URL); without items on this server that address goes away before the emulator starts.
    if ($RelayItemsPort -gt 0 -and (Get-Content -LiteralPath (Join-Path $out 'relay-items.txt') -ErrorAction SilentlyContinue | Select-Object -First 1) -ne "$RelayItemsPort") { Remove-Item Env:D1_ITEMS_URL -ErrorAction SilentlyContinue }
    $script:RelayItemsDir = if ($RelayItemsPort -gt 0) { $out } else { $null }
    $winServers += $relayRun.Process
    $script:TogetherPeer = $relayRun.Peer
    if ($relayRun.Peer) { $npid = $relayRun.Peer.Player }   # the name this tester has in the shared set
    $receipt.hosted.relaySession = $relayRun.Session
    $still = @(Get-D1StillTaken $taken $relayRun.Moved $LowPortOffset)
    if ($still.Count) { Stop-WinServers; throw (Get-D1TakenRefusal $still) }
    # Only loopback and the lab address (the contained network's host address) may be listened on, as for the local servers; a relay
    # outside that is stopped by its pid.
    $scope = Get-D1ListenerScope @($relayRun.Process.Id) $(if ($Contained) { $ContainedHost } else { $LabIp }) -AnyUdp:($env:D1_DIRECT -eq '1')
    $scope.Lines | Set-Content -LiteralPath (Join-Path $out 'listeners.txt')
    if ($scope.Outside.Count) { Stop-WinServers; throw "Refusing: a server listener is outside loopback/lab: $(@($scope.Outside | ForEach-Object { "$($_.LocalAddress):$($_.LocalPort)" }) -join ' ')" }
    Set-Content -LiteralPath (Join-Path $out 'servers.ready') -Value 'ready'
    Write-D1BootProgress 'servers ready (hosted)'
}
# Informational only: a bounded connect (5 s at most), never a reason to refuse or fail the start.
Write-D1BootProgress 'reachability probe start'
$reach443 = $false
$probe = $null
try {
    $probe = New-Object Net.Sockets.TcpClient
    $reach443 = [bool]($probe.ConnectAsync($target, $serverPorts.Host[443]).Wait(5000) -and $probe.Connected)
} catch { $reach443 = $false } finally { if ($probe) { try { $probe.Dispose() } catch { } } }
$receipt.windowsReaches443 = [ordered]@{ address = $target; ok = $reach443 }
Write-D1BootProgress 'reachability probe done'
if ($NoEmulator) {
    # Servers only: hold them until `stop` appears in the output folder or the time is up.
    $receipt.serverPids = @($winServers.Id)
    $receipt | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $out 'receipt.json') -Encoding utf8
    "Servers up (pids $(@($winServers.Id) -join ' ')); create $(Join-Path $out 'stop') to stop them"
    $end = if ($Minutes -gt 0) { (Get-Date).AddMinutes($Minutes) } else { [DateTime]::MaxValue }
    while ((Get-Date) -lt $end -and ($friends -ne 'serve' -or (Get-Process -Id $servePid -ErrorAction SilentlyContinue)) -and -not (Test-Path -LiteralPath (Join-Path $out 'stop')) -and
        -not @($winServers | Where-Object HasExited).Count) { Start-Sleep -Seconds 1 }
    $receipt.serversExitedByThemselves = @($winServers | Where-Object HasExited | ForEach-Object { $_.Id })
    Stop-WinServers
    $receipt.endedUtc = [DateTime]::UtcNow.ToString('o')
    $receipt | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $out 'receipt.json') -Encoding utf8
    "Run evidence: $out"
    return
}

# -- emulator -------------------------------------------------------------------------------------
Write-D1BootProgress 'add-type win start'
Add-Type -Namespace D1 -Name Win -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
[DllImport("user32.dll")] public static extern uint MapVirtualKey(uint code, uint type);
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
[DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
[StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
'@
Write-D1BootProgress 'add-type win done'
Add-Type -AssemblyName System.Drawing
Write-D1BootProgress 'add-type drawing done'
function Snap([IntPtr]$h, [string]$file) {
    $r = New-Object D1.Win+RECT
    if (-not [D1.Win]::GetWindowRect($h, [ref]$r)) { return }
    $w = $r.Right - $r.Left; $hh = $r.Bottom - $r.Top
    if ($w -le 0 -or $hh -le 0) { return }
    $bmp = $null; $g = $null
    # A locked or disconnected session makes CopyFromScreen throw, a PC short of memory the bitmap
    # itself ("Parameter is not valid"); a missing frame must never abort the run (and orphan the
    # emulator and servers).
    try { $bmp = New-Object Drawing.Bitmap $w, $hh; $g = [Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($r.Left, $r.Top, 0, 0, $bmp.Size); $bmp.Save($file, [Drawing.Imaging.ImageFormat]::Png) }
    catch { Add-Content -LiteralPath (Join-Path $out 'frames-skipped.log') "$([DateTime]::UtcNow.ToString('o')) $($_.Exception.Message)" }
    finally { if ($g) { $g.Dispose() }; if ($bmp) { $bmp.Dispose() } }
}
function Tap([IntPtr]$h, [string]$key) {
    $vk = [uint32][Windows.Forms.Keys]::$key
    $scan = [D1.Win]::MapVirtualKey($vk, 0)
    if (-not $NoForeground) {
        if ([D1.Win]::GetForegroundWindow() -ne $h) {
            # A background process may only take the foreground right after keyboard input; a
            # bare Alt press/release grants that without typing anything.
            [D1.Win]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero); [D1.Win]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)
            [void][D1.Win]::ShowWindow($h, 9)
            [void][D1.Win]::SetForegroundWindow($h)
            Start-Sleep -Milliseconds 300
        }
        if ([D1.Win]::GetForegroundWindow() -eq $h) {
            [D1.Win]::keybd_event([byte]$vk, [byte]$scan, 0, [UIntPtr]::Zero)
            Start-Sleep -Milliseconds 120
            [D1.Win]::keybd_event([byte]$vk, [byte]$scan, 2, [UIntPtr]::Zero)
            return 'foreground'
        }
    }
    [void][D1.Win]::PostMessage($h, 0x100, [IntPtr]$vk, [IntPtr](1 -bor ($scan -shl 16)))
    Start-Sleep -Milliseconds 120
    [void][D1.Win]::PostMessage($h, 0x101, [IntPtr]$vk, [IntPtr]((1 -bor ($scan -shl 16)) -bor 0xC0000000))
    'posted'
}
# Which boot states the client is in after a chunk of the emulator log. $state holds the booleans
# Title, Wizard, Character and Start from before the chunk. When a chunk has both the Entering and the
# Leaving line of a state, the later one wins. Returns the new state; LeftWizard is true when the
# chunk has the Leaving line of profile_setup.
function Get-D1BootState([string]$text, [hashtable]$state) {
    $new = @{ Title = [bool]$state.Title; Wizard = [bool]$state.Wizard; Character = [bool]$state.Character; Start = [bool]$state.Start; LeftWizard = $false }
    foreach ($s in @(@('Title', 'bootflow:intro_screen_display'), @('Wizard', 'bootflow:profile_setup'), @('Character', 'character:signin'), @('Start', 'bootflow:start'))) {
        $q = [regex]::Escape($s[1])
        $last = $null
        foreach ($m in [regex]::Matches($text, "(Entering|Leaving) state '$q'")) { $last = $m.Groups[1].Value }
        if ($last) { $new[$s[0]] = ($last -eq 'Entering') }
        if ($s[0] -eq 'Wizard' -and $text -match "Leaving state '$q'") { $new.LeftWizard = $true }
    }
    $new
}
Add-Type -AssemblyName System.Windows.Forms
Write-D1BootProgress 'add-type forms done'
$userDir = Join-Path (Split-Path $exe) 'user'
# The D1 shadPS4 build (shadps4-0.19.0-local-ip.patch) reports this as the guest's own address;
# a stock build ignores it and falls back to its blocked 1.1.1.1 probe.
if ($LabIp) { $env:D1_GUEST_IP = $LabIp } else { Remove-Item env:D1_GUEST_IP -ErrorAction SilentlyContinue }
$receipt.guestIpOverride = $env:D1_GUEST_IP
# The contained network (hosted servers, an emulator that carries it): the host side address and the names that resolve to the guest
# address. The emulator fails closed on a bad value, and is stopped below when it does not say it has the network.
if ($Contained) { $env:D1_NET_CONTAINED = $ContainedHost; $env:D1_NET_HOSTS = $HostsEnv }
else { Remove-Item -Path env:D1_NET_CONTAINED, env:D1_NET_HOSTS -ErrorAction SilentlyContinue }   # an emulator that is not confirmed contained never inherits them
Set-D1NetLowPortEnv $(if ($Contained) { $LowPortOffset } else { 0 })
if ($script:TogetherPeer) { $env:D1_NET_SELF = $script:TogetherPeer.Address }   # Play together: this tester's address in the shared set, and (below) their name there
Set-D1NetHostPortsEnv $(if ($Contained) { $HostPorts } else { '' })
Set-D1NetMovedPortsEnv $(if (-not $MovePorts) { } elseif ($relayRun) { $relayRun.Moved } else { $serverPorts.Moved })
# The D1 emulator ignores keyboard and mouse while its window is unfocused (D1_FOCUS_INPUT_GATE, on by default), so typing
# in another window can't skip a cutscene. Lab runs drive the game with key messages posted to the window (d1-pad.ps1 -Post),
# often with the desktop locked, so lab mode turns the gate off unless the caller set it. Tester mode keeps the default.
if (-not $Tester -and -not $env:D1_FOCUS_INPUT_GATE) { $env:D1_FOCUS_INPUT_GATE = '0' }
# Tester mode only: a fresh shadPS4 has the network and the local shadNet off, so it could not reach these servers.
# Only the settings in shadps4-config.d1.json are set; every other key stays. Lab mode never touches config.json.
# (The launcher saves config.json before this and restores it after the session, so these keys are set again each start.)
if ($Tester -and -not $NoEmulator) { Write-D1BootProgress 'emulator config start' }   # before the block: tests read its first line
if ($Tester -and -not $NoEmulator) {
    $receipt.emulatorConfig = Update-D1EmulatorConfig (Join-Path $userDir 'config.json')
    Write-D1BootProgress 'emulator config done'
    # users.json: user 1000 signs in to the local shadNet (a fresh emulator has it off). Lab mode never touches it.
    Write-D1BootProgress 'emulator users start'
    $receipt.emulatorUsers = Update-D1EmulatorUsers (Join-Path $userDir 'users.json') -Npid $npid
    Write-D1BootProgress 'emulator users done'
    # A fresh emulator otherwise stops at a modal "Save Migration" question before the game starts (D1Paths.ps1).
    Write-D1BootProgress 'emulator home start'
    $receipt.emulatorHome = Initialize-D1EmulatorHome $userDir
    Write-D1BootProgress 'emulator home done'
}
$shadLog = Join-Path $userDir 'log\shad_log.txt'
# The contained network is confirmed from this start's log only: an old log (the lab scripts remove it too) must not confirm it.
if ($Contained) { Remove-Item -LiteralPath $shadLog -Force -ErrorAction SilentlyContinue }
$started = Get-Date
$emu = $null
$emuStartError = $null
$emuStartException = $null
# Downloaded releases can carry Mark-of-the-Web (Zone.Identifier); clear it and start directly via
# CreateProcess (UseShellExecute = $false) so SmartScreen cannot block inside ShellExecuteExW under a hidden host.
Unblock-File -LiteralPath $exe -ErrorAction SilentlyContinue
Write-D1BootProgress 'emulator start'
try {
    $emuPsi = [Diagnostics.ProcessStartInfo]::new($exe)
    $emuPsi.WorkingDirectory = Split-Path $exe
    $emuPsi.UseShellExecute = $false
    if ($ClientPatch) {
        $emuPsi.ArgumentList.Add('-p')
        $emuPsi.ArgumentList.Add((Get-Item -LiteralPath $ClientPatch).FullName)
    } else {
        $emuPsi.ArgumentList.Add('-i')
    }
    $emuPsi.ArgumentList.Add('-g')
    $emuPsi.ArgumentList.Add($launch)
    $emu = [Diagnostics.Process]::Start($emuPsi)
} catch { $emuStartError = $_.Exception.Message; $emuStartException = $_.Exception }
# Keeping the handle makes ExitCode readable once the emulator has ended; a failure here is not a failed start.
if ($emu) { try { $null = $emu.Handle } catch { } }
if (-not $emu) {
    Write-D1BootProgress 'emulator start failed'
    # Windows would not start the program at all: the servers started above must not outlive this failed start.
    $receipt.emulatorExitedByItself = $false
    $receipt.refused = @('the emulator did not start')
    $receipt.endedUtc = [DateTime]::UtcNow.ToString('o')
    if ($LabIp) { Stop-WinServers } else { New-Item -ItemType File -Path (Join-Path $out 'stop') -Force | Out-Null; $server.WaitForExit(30000) | Out-Null }
    $receipt | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $out 'receipt.json') -Encoding utf8
    throw (Get-D1BlockedStartHint (Split-Path $exe -Leaf) $emuStartError "The game's emulator did not start ($emuStartError)." $emuStartException)
}
Write-D1BootProgress 'emulator started'
$script:EmuStartedUtc = [DateTime]::UtcNow
$script:EmuExitLog = Join-Path $out 'emulator-exit.log'
[IO.File]::WriteAllText($script:EmuExitLog, "started $($script:EmuStartedUtc.ToString('o')) pid=$($emu.Id)`n")
$receipt.emulatorPid = $emu.Id
# The bots a hosted server puts in a lone player's Crucible match: the native game starts their program itself (native/src/d1bots.c), shadPS4 does not.
if ($Hosted -and $env:D1_BOTS_PYTHON -and $env:D1_BOTS_SCRIPT -and (Split-Path (Split-Path $exe) -Leaf) -ne 'native') {
    try { Start-Process -FilePath $env:D1_BOTS_PYTHON -ArgumentList ((ConvertTo-D1ProcessArg $env:D1_BOTS_SCRIPT), 'server-fill') -WindowStyle Hidden -ErrorAction Stop }
    catch { Write-Warning "Crucible bots: $($_.Exception.Message)" }
}
# Hosted: the session script is told 'ready' only when the emulator runs on a network that is checked: after its confirmation line
# in the contained network (below), at once when the lab network's gates were passed above.
if ($Hosted -and -not $Contained) { Write-D1Status 'ready' }
if ($Contained) {
    # The emulator must run with the firewall block OR this line, never neither: the block was not checked, so the line is the gate.
    # Within $ContainedLineSeconds seconds its log must say it has the contained network; otherwise it is stopped by its pid, the
    # servers are stopped and the start fails.
    $wantLine = '^.*D1 contained network: 10\.77\.0\.2 -> 127\.77\.0\.2(?!\d).*$'
    $confirmed = $null
    # Before that line the emulator reads and rebuilds every saved shader, with no window. That takes minutes after a graphics driver
    # update (R-FBR0JFM6) or from a cold disk (R-Q3Q3M3GY), so while it keeps using the processor or reading files it gets up to
    # 9 minutes (the relay ends an unused session at 10); an idle one gets no more than before.
    $lineDeadline = $started.AddSeconds($ContainedLineSeconds); $busyLimit = $started.AddSeconds($D1EmulatorLineSeconds); $cpuSeen = 0.0; $readsSeen = 0L; $logText = ''; $logSeen = 0L; $cpuAt = Get-Date; $busySaid = $false
    while (-not $confirmed -and (Get-Date) -lt $lineDeadline -and -not $emu.HasExited) {
        Update-D1EmulatorWindow
        if (Test-Path -LiteralPath $shadLog -PathType Leaf) {
            try {
                $fs = [IO.File]::Open($shadLog, 'Open', 'Read', 'ReadWrite, Delete')
                try { $logText = (New-Object IO.StreamReader($fs)).ReadToEnd() } finally { $fs.Dispose() }
                $m = [regex]::Match($logText, $wantLine, 'Multiline')
                if ($m.Success) { $confirmed = $m.Value.Trim() }
            } catch { }
        }
        if (-not $confirmed) { Start-Sleep -Milliseconds 250 }
        if ((Get-Date) -ge $cpuAt.AddSeconds(10)) {
            $cpuAt = Get-Date
            $cpu = try { $emu.Refresh(); $emu.TotalProcessorTime.TotalSeconds } catch { $cpuSeen }
            $reads = Get-D1ProcessReads $emu
            $until = Get-D1BusyDeadline $lineDeadline $busyLimit $cpuAt ($cpu - $cpuSeen) (Get-D1ReadsSince $reads $readsSeen $logText.Length $logSeen)
            if ($until -gt $lineDeadline) {
                $lineDeadline = $until
                if (-not $busySaid) { $busySaid = $true; Write-D1BootProgress 'the emulator is still preparing its graphics' }
            }
            $cpuSeen = $cpu; $logSeen = $logText.Length
            if ($reads -gt 0) { $readsSeen = $reads }
        }
    }
    if (-not $confirmed) {
        $why = if ($emu.HasExited) { "the emulator exited (code $($emu.ExitCode)) before it said so" } else { "none in $([int]((Get-Date) - $started).TotalSeconds) s" }
        $endedByItself = $emu.HasExited
        if (-not $emu.HasExited) { $script:EmuStoppedByUs = $true; Stop-Process -Id $emu.Id -Force -ErrorAction SilentlyContinue; $emu.WaitForExit(15000) | Out-Null }
        Write-D1EmulatorExit
        $receipt.emulatorExitedByItself = $endedByItself
        $receipt.containedNetworkConfirmed = $false
        $receipt.refused = @('emulator log line: D1 contained network: 10.77.0.2 -> 127.77.0.2')
        $receipt.emulatorWindowSeen = $script:EmuWindowSeen
        if ($script:EmuExitInfo) { $receipt.emulatorExit = $script:EmuExitInfo; $receipt.emulatorExitCode = $script:EmuExitInfo.code }
        $receipt.endedUtc = [DateTime]::UtcNow.ToString('o')
        Stop-WinServers
        $receipt | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $out 'receipt.json') -Encoding utf8
        # It ended on its own before it opened a window: say that, with the code, instead of the missing line.
        if ($endedByItself -and -not $script:EmuWindowSeen -and $script:EmuExitInfo) { throw (Get-D1EmulatorEndedText $script:EmuExitInfo.seconds $script:EmuExitInfo.code) }
        throw "Refusing: the emulator did not confirm the contained network ($why); it was stopped by its process id $($emu.Id)."
    }
    $receipt.containedNetworkConfirmed = $true
    Write-D1Status 'ready'
    $receipt.containedNetworkLine = $confirmed
}
$taps = 0; $nextSnap = $started.AddSeconds(15); $shot = 0
$logPos = 0L; $inWizard = $false; $wizardTapCount = 0; $nextWizardTap = Get-Date; $nextLogRead = Get-Date
$atTitle = $false; $titleStateTaps = 0; $nextTitleStateTap = Get-Date
$atStart = $false; $startSince = $null; $startTapCount = 0; $nextStartTap = Get-Date
$atCharacter = $false; $characterSince = $null; $characterTapCount = 0; $nextCharacterTap = Get-Date
$end = if ($Minutes -gt 0) { $started.AddMinutes($Minutes) } else { [DateTime]::MaxValue }
# A stuck run can end early and cleanly: create OUT\stop (as with -ServersOnly); the evidence still runs.
$stopFile = Join-Path $out 'stop'
$noWindowSaid = $false; $noWindowLine = $null
foreach ($note in $envNotes) { Add-Content -LiteralPath (Join-Path $out 'input.log') "$([DateTime]::UtcNow.ToString('o')) $note" }
$itemsSyncAt = Get-Date
while (-not $emu.HasExited -and (Get-Date) -lt $end -and -not (Test-Path -LiteralPath $stopFile)) {
    Start-Sleep -Milliseconds 500
    # A reconnect to a server that stopped offering items turns relay-items.txt into none (the launcher reads it when its button is pressed).
    if ($script:RelayItemsDir -and (Get-Date) -ge $itemsSyncAt) { $null = Sync-D1RelayItems $script:RelayItemsDir; $itemsSyncAt = (Get-Date).AddSeconds(5) }
    $emu.Refresh()
    $h = $emu.MainWindowHandle
    if ($h -eq [IntPtr]::Zero) {
        # Alive but no window yet: leave it running (a cold start can compile shaders for minutes) and say so once.
        if (-not $script:EmuWindowSeen -and -not $noWindowSaid -and -not $emu.HasExited -and (Get-Date) -ge $started.AddSeconds($NoWindowSeconds)) {
            $noWindowSaid = $true
            $noWindowLine = "no window after $NoWindowSeconds s, still running"
            Write-Host $noWindowLine
            try { Add-Content -LiteralPath (Join-Path $out 'launcher.log') $noWindowLine } catch { }
        }
        continue
    }
    $script:EmuWindowSeen = $true
    # Only for lab runs: nothing reads the pictures of a launcher session (play-<date>-<time>), and each costs a player memory and time.
    if ((Get-Date) -ge $nextSnap -and $Name -notmatch '^play-\d{8}-\d{6}$') {
        $shot++; Snap $h (Join-Path $out ('frame-{0:D3}.png' -f $shot)); $nextSnap = (Get-Date).AddSeconds(15)
    }
    if (-not $OperatorInput -and $taps -lt $TitleTaps -and
        (Get-Date) -ge $started.AddSeconds($TitleDelaySeconds + $taps * $TapIntervalSeconds)) {
        $how = Tap $h $TitleKey; $taps++
        Add-Content -LiteralPath (Join-Path $out 'input.log') "$([DateTime]::UtcNow.ToString('o')) tap $TitleKey ($how)"
    }
    if (-not $OperatorInput -and (Get-Date) -ge $nextLogRead -and (Test-Path -LiteralPath $shadLog)) {
        $nextLogRead = (Get-Date).AddSeconds(1)
        try {
            $fs = [IO.File]::Open($shadLog, 'Open', 'Read', 'ReadWrite, Delete')
            try {
                if ($fs.Length -lt $logPos) {
                    # A new log: the states come from it, not from the old one.
                    $logPos = 0L; $atTitle = $false; $inWizard = $false; $atCharacter = $false; $atStart = $false
                }
                [void]$fs.Seek($logPos, 'Begin')
                $text = (New-Object IO.StreamReader($fs)).ReadToEnd()
                $logPos = $fs.Length
            } finally { $fs.Dispose() }
            # The timed taps can all land before the title: a boot that compiles shaders reached it
            # 4 minutes in (run base1, 6 Nov 2026). Tap again while the log says the title is up.
            $bootState = Get-D1BootState $text @{ Title = $atTitle; Wizard = $inWizard; Character = $atCharacter; Start = $atStart }
            $atTitle = $bootState.Title; $inWizard = $bootState.Wizard
            if ($bootState.Character -and -not $atCharacter) { $characterSince = Get-Date }
            $atCharacter = $bootState.Character
            if ($bootState.Start -and -not $atStart) { $startSince = Get-Date }
            $atStart = $bootState.Start
            if ($bootState.LeftWizard) {
                Add-Content -LiteralPath (Join-Path $out 'input.log') "$([DateTime]::UtcNow.ToString('o')) left profile_setup after $wizardTapCount wizard tap(s)"
            }
        } catch { }
    }
    if (-not $OperatorInput -and $atTitle -and $titleStateTaps -lt $TitleTaps -and (Get-Date) -ge $nextTitleStateTap) {
        $how = Tap $h $TitleKey; $titleStateTaps++; $nextTitleStateTap = (Get-Date).AddSeconds($TapIntervalSeconds)
        Add-Content -LiteralPath (Join-Path $out 'input.log') "$([DateTime]::UtcNow.ToString('o')) title tap $TitleKey ($titleStateTaps, $how; the log shows the title)"
    }
    if (-not $OperatorInput -and $atStart -and $startTapCount -lt $StartTaps -and
        (Get-Date) -ge $startSince.AddSeconds($StartGraceSeconds) -and (Get-Date) -ge $nextStartTap) {
        $how = Tap $h $TitleKey; $startTapCount++; $nextStartTap = (Get-Date).AddSeconds($TapIntervalSeconds)
        Add-Content -LiteralPath (Join-Path $out 'input.log') "$([DateTime]::UtcNow.ToString('o')) start tap $TitleKey ($startTapCount, $how; the log shows bootflow:start)"
    }
    if (-not $OperatorInput -and $atCharacter -and $characterTapCount -lt $CharacterTaps -and
        (Get-Date) -ge $characterSince.AddSeconds($CharacterGraceSeconds) -and (Get-Date) -ge $nextCharacterTap) {
        $how = Tap $h $TitleKey; $characterTapCount++; $nextCharacterTap = (Get-Date).AddSeconds($TapIntervalSeconds)
        Add-Content -LiteralPath (Join-Path $out 'input.log') "$([DateTime]::UtcNow.ToString('o')) character tap $TitleKey ($characterTapCount, $how; the log shows character:signin)"
    }
    if ($inWizard -and $wizardTapCount -lt $WizardTaps -and (Get-Date) -ge $nextWizardTap) {
        $how = Tap $h $TitleKey; $wizardTapCount++; $nextWizardTap = (Get-Date).AddSeconds($WizardIntervalSeconds)
        Add-Content -LiteralPath (Join-Path $out 'input.log') "$([DateTime]::UtcNow.ToString('o')) wizard tap $TitleKey ($wizardTapCount, $how)"
    }
}
$receipt.wizardTaps = $wizardTapCount
$receipt.characterTaps = $characterTapCount
$receipt.startTaps = $startTapCount
$receipt.emulatorExitedByItself = $emu.HasExited
if (-not $emu.HasExited) { $script:EmuStoppedByUs = $true; $script:EmuTimeLimit = (Get-Date) -ge $end; Stop-Process -Id $emu.Id; $emu.WaitForExit(15000) | Out-Null }
$receipt.emulatorExitCode = if ($emu.HasExited) { try { $emu.ExitCode } catch { $null } } else { $null }
Write-D1EmulatorExit
$receipt.emulatorWindowSeen = $script:EmuWindowSeen
if ($script:EmuExitInfo) { $receipt.emulatorExit = $script:EmuExitInfo }
$receipt.endedUtc = [DateTime]::UtcNow.ToString('o')

# -- evidence -------------------------------------------------------------------------------------
# The responder saves a player's record when the client's connection closes (Bungie's WorldServer
# saved on disconnect); give it a moment after the emulator exits before the servers are stopped.
Start-Sleep -Seconds 3
New-Item -ItemType File -Path (Join-Path $out 'stop') -Force | Out-Null
if ($LabIp) { Stop-WinServers } else { $server.WaitForExit(30000) | Out-Null }
$receipt.serverHost = if ($LabIp) { 'windows' } else { 'wsl' }
$receipt.serversStopped = Test-Path -LiteralPath (Join-Path $out 'servers-stopped.txt')
# shad_log.txt is the emulator's full log; shadps4.log holds only the launcher lines.
Copy-Item -LiteralPath (Join-Path $userDir 'log\shad_log.txt') -Destination (Join-Path $out 'emulator.log') -ErrorAction SilentlyContinue
Copy-Item -LiteralPath (Join-Path $userDir 'log\shadps4.log') -Destination (Join-Path $out 'launcher.log') -ErrorAction SilentlyContinue
# The copy above replaces the file the line was first written to while the emulator ran: put the line back when it is gone.
if ($noWindowLine) {
    try {
        $launcherLog = Join-Path $out 'launcher.log'
        if (-not ((Test-Path -LiteralPath $launcherLog) -and (Select-String -LiteralPath $launcherLog -SimpleMatch $noWindowLine -Quiet))) { Add-Content -LiteralPath $launcherLog $noWindowLine }
    } catch { }
}
$receipt.emulatorFault = @(Select-String -LiteralPath (Join-Path $out 'emulator.log') -Pattern 'Unhandled Exception code' -ErrorAction SilentlyContinue | ForEach-Object { $_.Line })
$guest = Join-Path $out 'guest-files'
foreach ($sub in 'temp', 'data', 'home') {
    $root = Join-Path $userDir $sub
    if (-not (Test-Path -LiteralPath $root)) { continue }
    Get-ChildItem -LiteralPath $root -Recurse -File | Where-Object { $_.LastWriteTime -ge $started } | ForEach-Object {
        $dest = Join-Path $guest ($sub + $_.FullName.Substring($root.Length))
        New-Item -ItemType Directory -Path (Split-Path $dest) -Force | Out-Null
        Copy-Item -LiteralPath $_.FullName -Destination $dest
    }
}
$receipt.guestCrashReport = @(Get-ChildItem -LiteralPath $guest -Recurse -Filter 'crash_info.txt' -ErrorAction SilentlyContinue).FullName
$receipt.nativeBootAccepted = $false
$receipt | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $out 'receipt.json') -Encoding utf8
"Run evidence: $out"
# The emulator ended on its own before it ever had a window (nothing here stopped it): that start failed. The servers are stopped and the
# receipt and both emulator files are written; the trap above writes boot-refused.txt and the status, as for every refusal.
if ($receipt.emulatorExitedByItself -and -not $script:EmuWindowSeen -and $script:EmuExitInfo) {
    throw (Get-D1EmulatorEndedText $script:EmuExitInfo.seconds $script:EmuExitInfo.code)
}
