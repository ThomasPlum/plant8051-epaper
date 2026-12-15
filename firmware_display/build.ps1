param(
    [string]$ArduinoCli = 'arduino-cli',
    [string]$BuildPath = '',
    [string]$ConfigFile = '',
    [int]$RxGpio = -1,
    [switch]$PanelVerified,
    [switch]$PartialVerified,
    [switch]$Rotate180,
    [switch]$Clean,
    [switch]$RxInvert
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
if (-not $ConfigFile) {
    # Prefer the config regenerated for this folder by prepare_new_computer.ps1;
    # the original one may point at an older project location.
    $ConfigFile = Join-Path $repo '.tools/arduino-cli.portable.yaml'
    if (-not (Test-Path -LiteralPath $ConfigFile)) { $ConfigFile = Join-Path $repo '.tools/arduino-cli.yaml' }
}
if (-not $BuildPath) { $BuildPath = Join-Path $PSScriptRoot 'build' }
. (Join-Path $PSScriptRoot 'build_support.ps1')
$paths=Get-PlantArduinoPaths -Repo $repo -ConfigFile $ConfigFile -BuildPath $BuildPath
$shared=Join-Path $paths.Root 'shared'
$allowedRx = @(-1,18,19,21,22,23,25,26,27,32,33,34,35,36,39)
if ($RxGpio -notin $allowedRx) { throw 'RX must be disabled (-1) or a measured candidate; revise pin policy only with wiring evidence.' }
if ($PartialVerified -and -not $PanelVerified) { throw 'Partial refresh requires a verified panel.' }
$includeFlag = '-I' + $shared
$cppFlags = $includeFlag + ' -DDISPLAY_UART_RX_GPIO=' + $RxGpio +
    ' -DDISPLAY_UART_RX_INVERT=' + [int]$RxInvert.IsPresent +
    ' -DDISPLAY_PANEL_VERIFIED=' + [int]$PanelVerified.IsPresent +
    ' -DDISPLAY_PARTIAL_VERIFIED=' + [int]$PartialVerified.IsPresent +
    ' -DDISPLAY_ROTATE_180=' + [int]$Rotate180.IsPresent
$buildArgs = @('compile','--profile','esp32_3_3_12','--config-file',$paths.Config,
    '--build-path',$paths.Build,'--build-property',('compiler.c.extra_flags=' + $includeFlag),
    '--build-property',('compiler.cpp.extra_flags=' + $cppFlags))
if ($Clean) { $buildArgs += '--clean' }
$buildArgs+=Get-PlantCompilerOverrides -Repo $repo -AsciiRoot $paths.Root
$buildArgs+=(Join-Path $paths.Root 'firmware_display')
$oldPythonEncoding=$env:PYTHONIOENCODING
$oldPythonUtf8=$env:PYTHONUTF8
try {
    $env:PYTHONIOENCODING='utf-8'; $env:PYTHONUTF8='1'
    & $ArduinoCli @buildArgs
    if ($LASTEXITCODE -ne 0) { throw "Display build failed ($LASTEXITCODE)." }
} finally {
    $env:PYTHONIOENCODING=$oldPythonEncoding; $env:PYTHONUTF8=$oldPythonUtf8
}
# Deliberately no upload command: a successful build does not verify hardware.
