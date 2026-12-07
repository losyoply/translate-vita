# Native capture plugin build - PowerShell port of build.sh (no MSYS2, no make).
#
#   .\build.ps1 -Sdk <vitasdk> -BearSSL <bearssl-0.6> -Python <python.exe>
#
# taiHEN (taihen.h + libtaihen_stub.a) comes from `vdpm install taihen` and lives
# under <Sdk>\arm-vita-eabi\{include,lib}; pass -Taihen to override.
param(
    [string]$Sdk = $env:VITASDK,
    [string]$BearSSL = '',
    [string]$Taihen = '',
    [string]$Python = 'python',
    [string[]]$Define = @(),
    [switch]$LocalOcr,
    [switch]$AutoOcr,
    [switch]$NotDesktop
)

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $PSCommandPath
$root = (Resolve-Path (Join-Path $here '..\..')).Path

if (-not $Sdk) { $Sdk = Join-Path $root 'toolchain\vitasdk' }
if (-not $BearSSL) { $BearSSL = Join-Path $root 'toolchain\bearssl-0.6' }
if (-not $Taihen) { $Taihen = Join-Path $Sdk 'arm-vita-eabi' }

$gcc = Join-Path $Sdk 'bin\arm-vita-eabi-gcc.exe'
$elfCreate = Join-Path $Sdk 'bin\vita-elf-create.exe'
$makeFself = Join-Path $Sdk 'bin\vita-make-fself.exe'
$size = Join-Path $Sdk 'bin\arm-vita-eabi-size.exe'

# cc1.exe lives in lib\gcc\... and loads the DLLs next to bin\, so bin must be on
# PATH or the driver exits 1 with no output at all.
$env:PATH = (Join-Path $Sdk 'bin') + ';' + $env:PATH

# gcc wants a writable TMPDIR; the platform temp area can be restricted, so keep
# the compiler's temporaries inside build/ (ignored by git).
$buildTmp = Join-Path $here 'build\tmp'
New-Item -ItemType Directory -Force $buildTmp | Out-Null
$env:TEMP = $buildTmp
$env:TMP = $buildTmp

$missing = @()
foreach ($tool in @($gcc, $elfCreate, $makeFself)) { if (-not (Test-Path $tool)) { $missing += "vitasdk tool: $tool" } }
$taiHeader = Join-Path $Taihen 'include\taihen.h'
if (-not (Test-Path $taiHeader)) { $missing += "taiHEN header: $taiHeader (run: vdpm install taihen)" }
$taiLib = Join-Path $Taihen 'lib\libtaihen_stub.a'
if (-not (Test-Path $taiLib)) { $missing += "taiHEN stub: $taiLib (run: vdpm install taihen)" }
$bearInc = Join-Path $BearSSL 'inc\bearssl.h'
if (-not (Test-Path $bearInc)) { $missing += "BearSSL header: $bearInc" }
$bearLib = Join-Path $BearSSL 'build\libbearssl.a'
if (-not (Test-Path $bearLib)) { $missing += "BearSSL library: $bearLib" }

if ($missing.Count -gt 0) {
    Write-Host 'Build cannot run yet, missing:' -ForegroundColor Yellow
    $missing | ForEach-Object { Write-Host "  - $_" }
    exit 2
}

Push-Location $here
try {
    $build = Join-Path $here 'build'
    New-Item -ItemType Directory -Force $build | Out-Null

    Write-Host '[1/4] generating UI label bitmaps'
    & $Python (Join-Path $here 'generate_labels.py')
    if ($LASTEXITCODE -ne 0) { throw "generate_labels.py failed ($LASTEXITCODE)" }
    if (-not (Test-Path (Join-Path $build 'ui_labels.h'))) { throw 'ui_labels.h was not produced' }

    $remote = @(
        '-DPSV_REMOTE=1',
        ('-I' + (Join-Path $BearSSL 'inc')),
        '-ffunction-sections', '-fdata-sections', '-fno-builtin'
    )
    if (-not $NotDesktop) { $remote += '-DPSV_DESKTOP=1' }
    if ($LocalOcr) { $remote += '-DVTC_LOCAL_OCR' }
    if ($AutoOcr) { $remote += '-DVTC_AUTO_OCR' }
    foreach ($d in $Define) { $remote += $d }

    $elf = Join-Path $build 'capture.elf'
    $velf = Join-Path $build 'capture.velf'
    $suprx = Join-Path $build 'psv_translate_capture.suprx'

    Write-Host '[2/4] compiling'
    $localOcrDir = (Resolve-Path (Join-Path $here '..\local-ocr')).Path
    # The OCR runtime is linked only into builds that use it: the default build
    # stays byte-for-byte the upstream variant (no extra text, no 5 MB of .bss).
    $sources = @((Join-Path $here 'main.c'), (Join-Path $here 'hybrid_state.c'))
    $includes = @(('-I' + $build))
    if ($LocalOcr) {
        $sources += @((Join-Path $here 'ocr_bridge.c'),
                      (Join-Path $localOcrDir 'vocr.c'),
                      (Join-Path $localOcrDir 'vocr_lines.c'))
        $includes += ('-I' + $localOcrDir)
    }
    $gccArgs = @(
        '-std=gnu11', '-Os', '-Wall', '-Wextra', '-Werror',
        '-fno-tree-loop-distribute-patterns'
    ) + $remote + $includes + @(
        ('-I' + (Join-Path $Taihen 'include')),
        ('-L' + (Join-Path $Taihen 'lib')),
        '-nostdlib', '-Wl,-q,-z,nocopyreloc,-e,module_start',
        '-o', $elf
    ) + $sources + @(
        $bearLib,
        '-lSceDisplay_stub', '-lSceSysmem_stub', '-lSceLibKernel_stub', '-lSceIofilemgr_stub',
        '-lSceKernelThreadMgr_stub', '-lSceSysmodule_stub', '-lSceAppMgr_stub_weak',
        '-lSceNet_stub_weak', '-ltaihen_stub', '-lgcc'
    )
    & $gcc @gccArgs
    if ($LASTEXITCODE -ne 0) { throw "gcc failed ($LASTEXITCODE)" }

    Write-Host '[3/4] vita-elf-create'
    & $elfCreate -e (Join-Path $here 'exports.yml') $elf $velf
    if ($LASTEXITCODE -ne 0) { throw "vita-elf-create failed ($LASTEXITCODE)" }

    Write-Host '[4/4] vita-make-fself'
    # build.sh: the desktop variant is fself'd WITHOUT -c; -c (compressed) is for
    # the non-desktop variant only. The desktop asset must keep the plain VELF so
    # plugin_pairing.personalize() can patch the pairing slot inside it.
    $fselfArgs = @()
    if ($NotDesktop) { $fselfArgs += '-c' }
    $fselfArgs += @($velf, $suprx)
    & $makeFself @fselfArgs
    if ($LASTEXITCODE -ne 0) { throw "vita-make-fself failed ($LASTEXITCODE)" }

    & $size $elf
    Get-Item $suprx | ForEach-Object { Write-Host ("built {0} ({1:N0} bytes)" -f $_.Name, $_.Length) -ForegroundColor Green }
}
finally {
    Pop-Location
}


