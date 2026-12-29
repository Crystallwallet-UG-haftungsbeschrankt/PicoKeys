param([switch]$Test)
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    $fx = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319'
    $csc = Join-Path $fx 'csc.exe'
    $options = @('/nologo', '/codepage:65001', '/optimize+', '/warnaserror+', '/platform:anycpu',
        "/lib:$fx\WPF", '/r:WindowsBase.dll,PresentationCore.dll,PresentationFramework.dll,System.Xaml.dll',
        '/resource:Test.xaml,Test.xaml', 'Test.cs', 'Credential.cs', 'WindowsAuth.cs')
    & $csc /target:winexe /out:Test.exe @options
    if ($LASTEXITCODE) { throw 'Test.exe build failed' }
    if ($Test) {
        New-Item -ItemType Directory -Force obj | Out-Null
        & $csc /target:exe /main:Checks /out:obj\Checks.exe @options Checks.cs
        if ($LASTEXITCODE) { throw 'Checks.exe build failed' }
        & .\obj\Checks.exe
        if ($LASTEXITCODE) { throw 'Checks failed' }
    }
} finally { Pop-Location }
