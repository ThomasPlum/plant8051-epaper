param(
    [string]$Compiler='C:\Program Files\JetBrains\CLion 2025.2.2\bin\mingw\bin\g++.exe',
    [ValidateSet('A','B','C','D')][string]$ComparisonLabel,
    [string]$FontDirectory,
    [string]$PreviewPath='firmware_display/previews/status.pbm',
    [string]$OutputDirectory='build/host'
)
$ErrorActionPreference='Stop'
$repo=Split-Path -Parent $PSScriptRoot
$out=Join-Path $repo $OutputDirectory
$preview=Join-Path $PSScriptRoot 'previews'
$fontSrc='firmware_display/src'
if ($ComparisonLabel) {
    # Generated font sources, previews and the host executable share a scratch directory.
    $fontSrc=(Resolve-Path -LiteralPath $FontDirectory).Path
    $out=$preview=$fontSrc
}
New-Item -ItemType Directory -Force -Path $out,$preview | Out-Null
$sources=@('tests/host/test_display.cpp','shared/protocol.c',
    'firmware_display/src/frame_parser.cpp','firmware_display/src/canvas.cpp',
    "$fontSrc/font_subset.cpp","$fontSrc/digit_font.cpp",
    'firmware_display/src/display_view.cpp','firmware_display/src/pages.cpp','firmware_display/src/live_pages.cpp','firmware_display/src/page_samples.cpp',
    'firmware_display/src/epaper_driver/ssd1619.cpp',
    'diagnostics/esp32_rx_locator/src/pattern_parser.cpp')
$log=Join-Path $out 'display-tests.txt'
$runStarted=[DateTimeOffset]::Now.ToString('o')
@("Started: $runStarted",'Hardware tested: false',('Compiler: '+$Compiler)) |
    Set-Content -LiteralPath $log -Encoding utf8
$originalPath=$env:PATH
try {
    $env:PATH=(Split-Path -Parent $Compiler)+';'+$env:PATH
    # This MinGW linker rejects non-ASCII absolute -o paths; relative arguments
    # retain the real Unicode workspace without copying or renaming it.
    Push-Location -LiteralPath $repo
    foreach ($x in 0,1) {
        foreach ($y in 0,1) {
            if ($ComparisonLabel -and ($x -ne 0 -or $y -ne 1)) { continue }
            $exe="$OutputDirectory/display-tests-x$x-y$y.exe"
            $previewArgs=@()
            if ($x -eq 0 -and $y -eq 1) {
                $exe="$OutputDirectory/display-tests.exe"
                $previewArgs=@($PreviewPath)
                if ($ComparisonLabel) {
                    $exe=Join-Path (Resolve-Path -Relative $out) 'display-tests.exe'
                    # The test program opens the PBM via std::ofstream's narrow path API.
                    $previewArgs=@((Join-Path (Resolve-Path -Relative $preview) 'status.pbm'),$ComparisonLabel)
                }
            }
            $flags=@('-std=c++17','-Wall','-Wextra','-Werror','-pedantic','-O2','-Ishared','-Ifirmware_display/src',
                "-DPANEL_MIRROR_X=$x","-DPANEL_MIRROR_Y=$y")
            "Command: $Compiler $flags $sources -o $exe" | Add-Content -LiteralPath $log -Encoding utf8
            & $Compiler @flags @sources -o $exe
            if ($LASTEXITCODE -ne 0) { throw "Display host compilation failed (X=$x Y=$y)." }
            "Command: $exe $previewArgs" | Add-Content -LiteralPath $log -Encoding utf8
            & ".\$exe" @previewArgs | ForEach-Object {
                "X=$x Y=$y $_" | Add-Content -LiteralPath $log -Encoding utf8
                Write-Host "X=$x Y=$y $_"
            }
            if ($LASTEXITCODE -ne 0) { throw "Display host tests failed (X=$x Y=$y)." }
        }
    }
    ('Completed: '+[DateTimeOffset]::Now.ToString('o')) | Add-Content -LiteralPath $log -Encoding utf8
} finally { Pop-Location; $env:PATH=$originalPath }
