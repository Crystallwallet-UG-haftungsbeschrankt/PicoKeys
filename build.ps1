param([switch]$DesktopOnly, [switch]$Test)
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
$originalPath = $env:Path
try {
    if (-not $DesktopOnly) {
        # A local STM32CubeIDE installation may already contain the necessary
        # compiler, Ninja and CMake. Never modify the system or user PATH.
        foreach ($tool in @('cmake', 'ninja', 'arm-none-eabi-gcc')) {
            if (-not (Get-Command "$tool.exe" -ErrorAction SilentlyContinue)) {
                $candidate = Get-ChildItem -Path "C:\ST\STM32CubeIDE_*\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.*\tools\bin\$tool.exe" -File -ErrorAction SilentlyContinue |
                    Sort-Object FullName -Descending | Select-Object -First 1
                if ($candidate) { $env:Path = $candidate.DirectoryName + ';' + $env:Path }
            }
        }
        if ($Test) {
            & python -X utf8 firmware/build.py --host
            if ($LASTEXITCODE) { throw 'FIDO host tests failed.' }
        }
        & python -X utf8 firmware/build.py
        if ($LASTEXITCODE) { throw 'Firmware-Build fehlgeschlagen.' }
    }
    foreach ($project in @('app', 'test')) {
        $arguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "$project\build.ps1")
        if ($Test) { $arguments += '-Test' }
        & powershell.exe @arguments
        if ($LASTEXITCODE) { throw "Build fehlgeschlagen ($project)." }
    }
    $target = Join-Path $PSScriptRoot 'out\v2-dev'
    New-Item -ItemType Directory -Force -Path $target | Out-Null
    foreach ($file in @('app\PicoKeys.exe', 'test\Test.exe', 'README.md', 'README.en.md', 'LICENSE',
                         'THIRD_PARTY.md', 'THIRD_PARTY.en.md', 'PRUEFUNG.md', 'PRUEFUNG.en.md')) {
        Copy-Item -LiteralPath $file -Destination $target
    }
    Copy-Item -LiteralPath 'Lizenzen' -Destination $target -Recurse -Force
    Get-ChildItem -LiteralPath $target -File | Where-Object Extension -In '.exe', '.uf2' |
        Get-FileHash -Algorithm SHA256 | Format-Table Hash, Path -AutoSize
}
finally {
    $env:Path = $originalPath
    Pop-Location
}
