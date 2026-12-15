# Build the BigFont tables, or the small Glyph table for generate_font.py.
param(
    [ValidateRange(1,16)][int]$Supersample = 4,
    [ValidateRange(0.01,1.0)][double]$Threshold = 0.20,
    [string]$TextCharacters,
    [string]$LargeCharacters,
    [string]$SmallFallback,
    [ValidateRange(0,16)][double]$SmallStroke = 0,
    [ValidateRange(0,16)][double]$LargeStroke = 0,
    [ValidateRange(0,32)][double]$MeterStroke = 0,
    [ValidateRange(0,48)][double]$ClockStroke = 0,
    [ValidateRange(0.01,1.0)][double]$SmallThreshold = $Threshold,
    [ValidateRange(0.01,1.0)][double]$LargeThreshold = $Threshold,
    [ValidateRange(0.01,1.0)][double]$MeterThreshold = $Threshold,
    [ValidateRange(0.01,1.0)][double]$ClockThreshold = $Threshold,
    [ValidateRange(1,16)][int]$SmallSupersample = $Supersample,
    [ValidateRange(1,16)][int]$LargeSupersample = $Supersample,
    [ValidateRange(1,16)][int]$MeterSupersample = $Supersample,
    [ValidateRange(1,16)][int]$ClockSupersample = $Supersample,
    [string]$OutputDirectory = (Join-Path $PSScriptRoot '../src')
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$fontPath = Join-Path $env:LOCALAPPDATA 'Microsoft/Windows/Fonts/ChenYuluoyan-2.0-Thin.ttf'
Add-Type -AssemblyName PresentationCore
$typeface = [Windows.Media.GlyphTypeface]::new([uri]$fontPath)

function Get-Outline([char]$ch, $face=$typeface) {
    if (-not $face.CharacterToGlyphMap.ContainsKey([int]$ch)) { throw "Missing glyph U+$(('{0:X4}' -f [int]$ch))" }
    return $face.GetGlyphOutline($face.CharacterToGlyphMap[[int]$ch], 64, 64)
}

# Render outlines directly so the rasterizer cannot substitute a system face.
# The stroke is applied in target-pixel units, before supersampling.
function Get-BitmapRows($shape, $matrix, $stroke, $width, $height, $Supersample, $Threshold) {
    $rowBytes = [int][math]::Ceiling($width/8)
    $bits = [byte[]]::new($rowBytes*$height)
    if ($shape.Bounds.IsEmpty) { return ,$bits }
    $outline = $shape.Clone()
    $outline.Transform = [Windows.Media.MatrixTransform]::new($matrix)
    $visual = [Windows.Media.DrawingVisual]::new()
    $dc = $visual.RenderOpen()
    $dc.PushTransform([Windows.Media.ScaleTransform]::new($Supersample,$Supersample))
    $brush = [Windows.Media.Brushes]::Black
    $pen = $null
    if ($stroke -gt 0) {
        $pen = [Windows.Media.Pen]::new($brush,$stroke)
        $pen.LineJoin = 'Round'
    }
    $dc.DrawGeometry($brush,$pen,$outline)
    $dc.Pop()
    $dc.Close()
    $w = $width*$Supersample
    $h = $height*$Supersample
    $image = [Windows.Media.Imaging.RenderTargetBitmap]::new($w,$h,96,96,[Windows.Media.PixelFormats]::Pbgra32)
    $image.Render($visual)
    $pixels = [byte[]]::new(4*$w*$h)
    $image.CopyPixels($pixels,4*$w,0)
    $cutoff = 255*$Supersample*$Supersample*$Threshold
    for ($y=0; $y -lt $height; ++$y) {
        for ($x=0; $x -lt $width; ++$x) {
            $coverage = 0
            for ($sy=0; $sy -lt $Supersample; ++$sy) {
                $i = 4*(($y*$Supersample+$sy)*$w+$x*$Supersample)+3
                for ($sx=0; $sx -lt $Supersample; ++$sx) { $coverage += $pixels[$i+4*$sx] }
            }
            if ($coverage -ge $cutoff) {
                $index = $y*$rowBytes+($x -shr 3)
                $bits[$index] = $bits[$index] -bor (128 -shr ($x -band 7))
            }
        }
    }
    if (-not ($bits -ne 0)) { throw "Empty bitmap for '$ch'" }
    return ,$bits
}

$sha = (Get-FileHash -LiteralPath $fontPath -Algorithm SHA256).Hash.ToLowerInvariant()
$output = [Text.StringBuilder]::new()
[void]$output.AppendLine("// Generated from ChenYuluoyan 2.0 Thin, SIL OFL 1.1 (see font_source/Chen-OFL.txt).")
[void]$output.AppendLine("// Source SHA256: $sha.")
function Add-TextTable($characters,$height,$type,$name,$textStroke,$samples,$coverage) {
    [void]$output.AppendLine("// ${height}px: stroke $textStroke px, ${samples}x supersampling, coverage $coverage.")
    [void]$output.AppendLine("const $type ${name}[] = {")
    $ratio = $height/16
    foreach ($ch in $characters.ToCharArray()) {
        $stroke = $textStroke
        if ($height -eq 16 -and $SmallFallback -and $SmallFallback.Contains($ch)) {
            $shape = Get-Outline $ch $noto
            $stroke = 0
        } else {
            $shape = Get-Outline $ch
        }
        $b = $shape.Bounds
        $width = if ([int]$ch -lt 128 -or ($height -eq 24 -and [int]$ch -eq 0xb0)) { $height/2 } else { $height }
        $matrix = [Windows.Media.Matrix]::Identity
        if (-not $b.IsEmpty) {
            if ([int]$ch -ge 0x3400 -and [int]$ch -le 0x9fff) {
                # Use the full cell for dense Han characters without stretching them.
                $scale = [math]::Min(14.8*$ratio/$b.Width,14.8*$ratio/$b.Height)
                $top = ($height-$scale*$b.Height)/2
            } else {
                $scale = [math]::Min(0.34*$ratio,($width-$ratio)/$b.Width)
                $top = [math]::Max(0.7*$ratio,[math]::Min(15*$ratio-$scale*$b.Height,14*$ratio+$scale*$b.Top))
            }
            $matrix = [Windows.Media.Matrix]::new($scale,0,0,$scale,($width-$scale*$b.Width)/2-$scale*$b.Left,$top-$scale*$b.Top)
            # Level the sloping crossbar of the original day glyph around the
            # cell centre. Preserve its outline, weight and coverage settings.
            if ($height -eq 24 -and [int]$ch -eq 0x65e5) {
                $matrix.Append([Windows.Media.Matrix]::new(1,0.34,0,1,0,-0.34*$width/2))
            }
        }
        $bits = Get-BitmapRows $shape $matrix $stroke $width $height $samples $coverage
        $stride = [int][math]::Ceiling($width/8)
        $rows = for ($i=0; $i -lt $bits.Length; $i+=$stride) {
            $hex = [BitConverter]::ToString($bits,$i,$stride).Replace('-','').ToLowerInvariant()
            '0x'+$hex.PadRight($height/4,'0')
        }
        [void]$output.AppendLine(('  {{0x{0:x4}u,{1},{{{2}}}}},' -f [int]$ch,$width,($rows -join ',')))
    }
    [void]$output.AppendLine("};`nconst size_t ${name}Count = sizeof($name)/sizeof(${name}[0]);")
}
if ($TextCharacters) {
    $file = 'font_subset.cpp'
    if ($SmallFallback) {
        $noto = [Windows.Media.GlyphTypeface]::new([uri](Join-Path $root 'font_source/NotoSansTC-wght.ttf'))
        [void]$output.AppendLine('// Dense 16 px fallback glyphs: Noto Sans TC (font_source/OFL.txt).')
    }
    [void]$output.AppendLine('#include "canvas.h"')
    [void]$output.AppendLine('namespace plant {')
    Add-TextTable $TextCharacters 16 'Glyph' 'kFont' $SmallStroke $SmallSupersample $SmallThreshold
    Add-TextTable $TextCharacters 24 'Glyph24' 'kFont24' $SmallStroke $SmallSupersample $SmallThreshold
    Add-TextTable $LargeCharacters 32 'Glyph32' 'kFont32' $LargeStroke $LargeSupersample $LargeThreshold
} else {
    $file = 'digit_font.cpp'
    [void]$output.AppendLine('#include "digit_font.h"')
    [void]$output.AppendLine('namespace plant {')
    foreach ($height in 32,48) {
        $name = "kDigits$height"
        $stroke,$samples,$coverage = if ($height -eq 32) {
            $MeterStroke,$MeterSupersample,$MeterThreshold
        } else {
            $ClockStroke,$ClockSupersample,$ClockThreshold
        }
        [void]$output.AppendLine("// ${height}px: stroke $stroke px, ${samples}x supersampling, coverage $coverage.")
        $width,$inkHeight,$chars = if ($height -eq 32) { 18,24,'0123456789.-' } else { 28,38,'0123456789:' }
        $baseline = ($height+$inkHeight)/2
        $offset = 0
        $glyphs = [Text.StringBuilder]::new()
        [void]$output.AppendLine("static const uint8_t ${name}Bits[] = {")
        foreach ($ch in $chars.ToCharArray()) {
            $shape = Get-Outline $ch
            $b = $shape.Bounds
            if ([char]::IsDigit($ch)) {
                $cell = $width
                $sx = [math]::Min(($cell-3)/$b.Width,$inkHeight/$b.Height)
                $sy = $inkHeight/$b.Height
                $top = $baseline-$inkHeight
            } else {
                $sx = $sy = $inkHeight/(Get-Outline '0').Bounds.Height
                $cell = [int][math]::Ceiling($sx*$b.Width)+4
                $top = if ($ch -eq '.') { $baseline-$sy*$b.Height } else { ($height-$sy*$b.Height)/2 }
            }
            $matrix = [Windows.Media.Matrix]::new($sx,0,0,$sy,($cell-$sx*$b.Width)/2-$sx*$b.Left,$top-$sy*$b.Top)
            $bits = Get-BitmapRows $shape $matrix $stroke $cell $height $samples $coverage
            [void]$output.AppendLine((($bits | ForEach-Object { '0x{0:x2}' -f $_ }) -join ',')+',')
            [void]$glyphs.AppendLine("  {'$ch',$cell,$offset},")
            $offset += $bits.Length
        }
        [void]$output.AppendLine("};`nstatic const BigGlyph ${name}Glyphs[] = {`n$glyphs};")
        [void]$output.AppendLine("const BigFont $name = {$height,$baseline,$($chars.Length),${name}Glyphs,${name}Bits};")
    }
}
[void]$output.AppendLine('} // namespace plant')
$path = Join-Path (Resolve-Path -LiteralPath $OutputDirectory) $file
[IO.File]::WriteAllText($path,$output.ToString().Replace("`r`n","`n"),[Text.UTF8Encoding]::new($false))
Write-Host "Generated $path"
