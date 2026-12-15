function Get-PlantArduinoPaths {
    param([string]$Repo,[string]$ConfigFile,[string]$BuildPath)
    $repoFull=[IO.Path]::GetFullPath($Repo)
    $asciiRoot=$repoFull
    if($repoFull -match '[^\x00-\x7F]|\s') {
        $fileSystem=New-Object -ComObject Scripting.FileSystemObject
        $asciiRoot=$fileSystem.GetFolder($repoFull).ShortPath
        if($asciiRoot -match '[^\x00-\x7F]|\s') {
            throw 'This ESP32 build needs an ASCII path without spaces, and the workspace has no usable Windows short-path alias.'
        }
        # A second CLI config points to exactly the same directories through
        # their existing 8.3 alias; no checkout or toolchain is moved/copied.
        $contents=[IO.File]::ReadAllText([IO.Path]::GetFullPath($ConfigFile))
        $contents=$contents.Replace($repoFull,$asciiRoot)
        $generated=Join-Path $repoFull '.tools/arduino-cli-ascii.yaml'
        if (!(Test-Path -LiteralPath $generated) -or [IO.File]::ReadAllText($generated) -cne $contents) {
            [IO.File]::WriteAllText($generated,$contents,[Text.UTF8Encoding]::new($false))
        }
        $ConfigFile=$generated.Replace($repoFull,$asciiRoot)
        $BuildPath=[IO.Path]::GetFullPath($BuildPath).Replace($repoFull,$asciiRoot)
        Write-Host ('Building the same workspace through Windows short path: '+$asciiRoot)
    }
    return [pscustomobject]@{Root=$asciiRoot;Config=$ConfigFile;Build=$BuildPath}
}

function Get-PlantCompilerOverrides {
    param([string]$Repo,[string]$AsciiRoot)
    if($Repo -eq $AsciiRoot) { return @() }
    $python=(Get-Command python.exe -ErrorAction Stop).Source
    $wrapper=Join-Path $AsciiRoot 'firmware_display/tools/arduino_compiler_wrapper.py'
    $internal=Join-Path $Repo '.tools/arduino-data/internal'
    $platform=$null
    if(Test-Path -LiteralPath $internal) {
        $platform=Get-ChildItem -LiteralPath $internal -Directory |
            Where-Object { $_.Name -like 'esp32_esp32_3.3.12_*' } | Select-Object -First 1
    }
    if($platform) { $platformFile=Join-Path $platform.FullName 'platform.txt' }
    else { $platformFile=Join-Path $Repo '.tools/arduino-data/packages/esp32/hardware/esp32/3.3.12/platform.txt' }
    if(-not (Test-Path -LiteralPath $platformFile)) { throw 'Install esp32:esp32@3.3.12 into the project CLI configuration first.' }
    $properties=@()
    foreach($line in [IO.File]::ReadAllLines($platformFile)) {
        if($line -match '^(recipe\.(?:c\.o|cpp\.o|S\.o|ar|c\.combine|size|objcopy\.bin|hooks\.objcopy\.postobjcopy\.3)\.pattern)=(.+)$') {
            $key=$matches[1]; $pattern=$matches[2]
            # Add a Python launcher before the original compiler executable.
            # Keep all recipe macros, flags, source files and output files intact.
            $prefix='"'+$python+'" "'+$wrapper+'" "'+$Repo+'" "'+$AsciiRoot+'" '
            $value=$key+'='+$prefix+$pattern
            # Windows PowerShell 5.1 passes embedded quotes to native programs
            # unescaped, which drops quotes such as -DARDUINO_BOARD="ESP32_DEV".
            # PowerShell 7.3+ (Standard argument passing) escapes them itself.
            if($PSVersionTable.PSVersion.Major -lt 7 -or $PSNativeCommandArgumentPassing -eq 'Legacy') {
                $value=$value.Replace('"','\"')
            }
            $properties+=@('--build-property',$value)
        }
    }
    return $properties
}
