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
    & .\app\build.ps1 -Test:$Test
    if ($Test) {
        & python -B -m unittest discover -s webtest/tests -p "test_*.py"
        if ($LASTEXITCODE) { throw 'Web test server tests failed.' }
        & node --test webtest/tests/verify_test.mjs webtest/tests/app_test.mjs
        if ($LASTEXITCODE) { throw 'Browser test checks failed.' }
    }
    $target = Join-Path $PSScriptRoot 'out\v2-dev.1'
    $web = Join-Path $target 'webtest'
    New-Item -ItemType Directory -Force -Path $web | Out-Null
    foreach ($file in @('Start.cmd', 'server.py', 'index.html', 'app.js', 'verify.js', 'style.css', 'README.md')) {
        Copy-Item -LiteralPath (Join-Path 'webtest' $file) -Destination $web
    }
    foreach ($file in @('app\PicoKeys.exe', 'README.md', 'README.en.md', 'LICENSE',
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
