# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723
param([int]$ExpectedMajor = $PSVersionTable.PSVersion.Major)
$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -ne $ExpectedMajor) {
    throw "Expected PowerShell $ExpectedMajor, got $($PSVersionTable.PSVersion)"
}

$repo = (Resolve-Path "$PSScriptRoot/../..").Path
$presets = (Get-Content "$repo/CMakePresets.json" -Raw -Encoding UTF8 | ConvertFrom-Json).configurePresets
$boards = 'panel4', 'panel86-v1', 'panel86-v3', 'panel10', 'paneljc', 'paneljc-v2', 'tab5', 'panels3', 'panels3-ws4'
if ((($presets.name | Sort-Object) -join ',') -cne (($boards | Sort-Object) -join ',')) {
    throw "Unexpected build presets: $($presets.name -join ', ')"
}

# Exercise the actual wrapper, including native argv quoting, without touching the checkout's ELF archive.
$temp = (Get-Item -LiteralPath ([IO.Path]::GetTempPath())).FullName
$work = (New-Item -ItemType Directory -Path $temp -Name "betta build $([guid]::NewGuid())").FullName
$savedIdf, $savedPython, $savedDefaults = $env:IDF_PATH, $env:IDF_PYTHON_ENV_PATH, $env:EXTRA_DEFAULTS
try {
    $env:IDF_PATH = "$work/mock idf"
    $env:IDF_PYTHON_ENV_PATH = "$work/venv"
    New-Item -ItemType Directory -Path "$work/scripts", "$env:IDF_PATH/tools" | Out-Null
    Copy-Item "$repo/scripts/build.ps1" "$work/scripts/"
    python -m venv --without-pip $env:IDF_PYTHON_ENV_PATH
    if ($LASTEXITCODE) { throw 'Cannot create the test Python environment' }
    'import json, sys; print(json.dumps(sys.argv[1:]))' | Set-Content "$env:IDF_PATH/tools/idf.py" -Encoding ASCII

    foreach ($preset in $presets) {
        $board = $preset.name
        $chip = if ($board -in 'panels3', 'panels3-ws4') { 'esp32s3' } else { 'esp32p4' }
        $rsp = $board -in 'panel10', 'panel86-v1', 'panel86-v3'
        foreach ($overlay in '', 'config/extra defaults;config/second') {
            $env:EXTRA_DEFAULTS = $overlay
            $defaults = $preset.cacheVariables.SDKCONFIG_DEFAULTS
            $forward = @('build')
            if ($overlay) {
                $defaults += ";$overlay"
                $forward = @('-p', 'TEST_ONLY', '-DNOTE=two words', 'reconfigure', 'build')
            }
            $expected = @('--preset', $board, '-B', "build/$board", '-D', "IDF_TARGET=$chip",
                          '-D', "SDKCONFIG_DEFAULTS=$defaults", '-D', "SDKCONFIG=$work/build/$board/sdkconfig")
            if ($rsp) { $expected += '-DCMAKE_NINJA_FORCE_RESPONSE_FILE=ON' }
            $expected += $forward

            $output = & "$work/scripts/build.ps1" $board @forward
            if ($LASTEXITCODE) { throw "$board exited with $LASTEXITCODE" }
            $actual = $output | ConvertFrom-Json
            # Ordinal comparison keeps argument boundaries significant.
            if (-not [string]::Equals(($actual -join [char]0), ($expected -join [char]0))) {
                throw "$board expected $(ConvertTo-Json -Compress -InputObject $expected), got $output"
            }
        }
        Write-Output "PASS $board target=$chip response_file=$rsp (build and overlay)"
    }
    Write-Output "PowerShell $($PSVersionTable.PSVersion) passed $($presets.Count) presets"
} finally {
    $env:IDF_PATH, $env:IDF_PYTHON_ENV_PATH, $env:EXTRA_DEFAULTS = $savedIdf, $savedPython, $savedDefaults
    if ((Split-Path -Parent $work) -eq $temp.TrimEnd('\')) {
        Remove-Item -LiteralPath $work -Recurse -Force
    }
}
