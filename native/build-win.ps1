# SPDX-License-Identifier: GPL-2.0-or-later
# d1native for Windows x64, built with MinGW-w64 gcc (the same gcc and gas the Linux build uses).
#   .\build-win.ps1                       builds .\d1native.exe
#   .\build-win.ps1 -Names path\aerolib.inl   with readable function names in the logs
# Windows has the loader, kernel/system/audio/gpu-queue HLE, the game patches, the Vulkan renderer and
# the SDL3 window/input; network over Winsock (src/win_net.c).
#   .\build-win.ps1 -Pgo gen             instrumented build: play it, it writes its profile to $env:D1_PGO_DIR
#   .\build-win.ps1 -Pgo use             rebuild optimised with the profile in $env:D1_PGO_DIR
#   .\build-win.ps1 -NoLto               without link-time optimisation (use it with D1_PROF=1: it keeps the tables the sampler names functions by)
# The Vulkan headers come from -VulkanInclude or $env:VULKAN_INCLUDE (a folder holding vulkan/vulkan.h).
param([string]$Mingw = '', [string]$Names = '', [string]$VulkanInclude = $env:VULKAN_INCLUDE,
      [ValidateSet('', 'gen', 'use')][string]$Pgo = '', [switch]$NoLto)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
if ($Mingw) { $env:PATH = "$Mingw;$env:PATH" }   # else gcc is taken from PATH (MinGW-w64 x86_64)
$srcs = 'loader','detour','d1guard','d1ammo','d1sparrow','d1damage','d1camera','d1play','settings','d1mission','d1mouse','d1tele','d1prompts','d1rate','d1bots','d1again','d1interp','d1precomp','d1jobs','hle_kernel','hle_system','hle_av','hle_gpu','drawq','recpool','fsr','d1scene','upscale','upscale_xess','upscale_pass','d1upscale','ui','input','gpu_capture','vk','draw','render','gcn','gcn_tile','gcn_translate','spirv','win32','win_net','hle_net','shadnet','d1mods','d1abilities','d1sprint','d1travel','d1discord' | ForEach-Object { "src/$_.c" }
$hleSrcs = $srcs | Where-Object { $_ -notmatch 'win32|win_net' }   # the files with HLE( ) functions
New-Item -ItemType Directory -Force build | Out-Null
$gen = @('-I', 'gen_hle.py', 'build') + $hleSrcs
if ($Names) { $gen += @('--names', $Names) }
python @gen
if ($LASTEXITCODE) { throw 'gen_hle.py failed' }
$cflags = '-O3','-g','-std=gnu11','-Wall','-Wextra','-Wno-unused-parameter','-Wno-format','-Wno-attributes','-Wno-missing-field-initializers',
          '-Wno-format-truncation','-mstackrealign','-fno-omit-frame-pointer','-D_FILE_OFFSET_BITS=64','-Ibuild','-Isrc','-I../mods/runtime','-Isrc/win32','-include','d1_win.h'
if ($VulkanInclude) { $cflags += "-I$VulkanInclude" }
# -flto and the profile flags go to every compile and to the link. hle_table.c takes neither: it declares
# the HLE functions loosely (only their addresses are taken).
$opt = @()
if (-not $NoLto) {
    $opt += '-flto=auto'
    if (Get-Command mingw32-make -ErrorAction SilentlyContinue) { $env:MAKE = 'mingw32-make' }   # parallel LTO
}
# Under LTO or profiling, gcc 15 stops with an internal error (choose_baseaddr) in functions that need both a
# realigned stack (-mstackrealign) and Windows unwind tables. The crash handler is a vectored one and follows
# frame pointers, so the tables go.
if (-not $NoLto -or $Pgo) { $opt += '-fno-asynchronous-unwind-tables' }
if ($Pgo) {
    if (-not $env:D1_PGO_DIR) { throw '-Pgo needs $env:D1_PGO_DIR (the profile folder)' }
    $prof = ([IO.Path]::GetFullPath([IO.Path]::Combine($PSScriptRoot, $env:D1_PGO_DIR))) -replace '\\', '/'
    New-Item -ItemType Directory -Force $prof | Out-Null
    if ($Pgo -eq 'gen') { $opt += "-fprofile-generate=$prof", '-DD1_PGO_GEN' }
    else {
        if (-not (Get-ChildItem $prof -Recurse -Filter *.gcda | Select-Object -First 1)) { throw "no profile (*.gcda) in $prof" }
        # threads update the counters without locks; code the run never reached stays optimised for speed
        $opt += "-fprofile-use=$prof", '-fprofile-correction', '-fprofile-partial-training', '-Wno-coverage-mismatch'
    }
}
New-Item -ItemType Directory -Force build/obj | Out-Null
& gcc -c -o build/obj/stub.o src/stub.S
if ($LASTEXITCODE) { throw 'gcc failed on stub.S' }
& gcc @cflags -c -o build/obj/hle_table.o build/hle_table.c
if ($LASTEXITCODE) { throw 'gcc failed on hle_table.c' }
$objs = @('build/obj/stub.o', 'build/obj/hle_table.o')
foreach ($c in $srcs + 'build/nid_names.c') {
    $o = 'build/obj/' + [IO.Path]::GetFileNameWithoutExtension($c) + '.o'
    & gcc @cflags @opt -c -o $o $c
    if ($LASTEXITCODE) { throw "gcc failed on $c" }
    $objs += $o
}
# the mod runtime (../mods/runtime) with its JavaScript engine, on its own flags
$qjs = '../mods/runtime/third_party/quickjs-ng'
foreach ($c in '../mods/runtime/d1mod.c', '../mods/runtime/d1mod_os.c', "$qjs/quickjs-amalgam.c") {
    $o = 'build/obj/' + [IO.Path]::GetFileNameWithoutExtension($c) + '.o'
    $how = if ($c -like '*quickjs*') { '-std=gnu11', '-w', '-D_GNU_SOURCE' } else { '-std=c11', '-Wall', "-I$qjs" }
    & gcc -O2 -g @how @opt -c -o $o $c
    if ($LASTEXITCODE) { throw "gcc failed on $c" }
    $objs += $o
}
& windres -O coff -o build/obj/icon.o src/d1native.rc
if ($LASTEXITCODE) { throw 'windres failed on d1native.rc' }
$objs += 'build/obj/icon.o'
& gcc @cflags @opt -o d1native.exe @objs -static -pthread -lm -lshell32 -lws2_32
if ($LASTEXITCODE) { throw 'gcc failed to link' }
# A player's PC has no MinGW: the exe may only need Windows' own DLLs (libwinpthread-1.dll is linked in).
$missing = & objdump -p d1native.exe | Select-String 'DLL Name: (lib\S+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }
if ($LASTEXITCODE) { throw 'objdump failed' }
if ($missing) { throw "d1native.exe needs a DLL that players do not have: $missing" }
Write-Host 'built d1native.exe'
