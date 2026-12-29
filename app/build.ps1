param([switch]$Test)
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    $framework = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319'
    $csc = Join-Path $framework 'csc.exe'
    New-Item -ItemType Directory -Force obj | Out-Null

    # Create a transparent, multi-size Windows icon from the key mark.
    Add-Type -AssemblyName System.Drawing
    $sizes = @(16, 20, 24, 32, 48, 64, 128)
    $ico = [IO.BinaryWriter]::new([IO.File]::Create("$PSScriptRoot\obj\PicoKeys.ico"))
    try {
        $ico.Write([uint16]0)
        $ico.Write([uint16]1)
        $ico.Write([uint16]$sizes.Count)
        $offset = 6 + 16 * $sizes.Count
        $images = @()
        foreach ($size in $sizes) {
            $bitmap = [Drawing.Bitmap]::new($size, $size)
            $g = [Drawing.Graphics]::FromImage($bitmap)
            $g.SmoothingMode = 'AntiAlias'
            $g.ScaleTransform($size / 64.0, $size / 64.0)
            $bg = [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml('#006D5C'))
            $pen = [Drawing.Pen]::new([Drawing.Color]::White, 6)
            $g.FillEllipse($bg, 1, 1, 62, 62)
            $g.DrawEllipse($pen, 29, 13, 21, 21)
            $g.DrawLine($pen, 33, 30, 14, 49)
            $g.DrawLine($pen, 18, 45, 24, 51)
            $g.DrawLine($pen, 24, 39, 29, 44)
            $stream = [IO.MemoryStream]::new()
            $bitmap.Save($stream, [Drawing.Imaging.ImageFormat]::Png)
            $images += ,$stream.ToArray()
            $ico.Write([byte[]]@($size, $size, 0, 0))
            $ico.Write([uint16]1)
            $ico.Write([uint16]32)
            $ico.Write([uint32]$stream.Length)
            $ico.Write([uint32]$offset)
            $offset += $stream.Length
            $stream.Dispose()
            $bg.Dispose()
            $pen.Dispose()
            $g.Dispose()
            $bitmap.Dispose()
        }
        foreach ($image in $images) { $ico.Write([byte[]]$image) }
    } finally { $ico.Dispose() }

    $options = @('/nologo', '/codepage:65001', '/optimize+', '/warnaserror+', '/platform:anycpu',
        "/lib:$framework\WPF", '/r:WindowsBase.dll,PresentationCore.dll,PresentationFramework.dll,System.Xaml.dll',
        '/r:System.Drawing.dll,System.Windows.Forms.dll', '/resource:PicoKeys.xaml,PicoKeys.xaml',
        '/win32icon:obj\PicoKeys.ico', 'PicoKeys.cs', 'PicoInput.cs')
    & $csc /target:winexe /out:PicoKeys.exe @options
    if ($LASTEXITCODE) { throw 'PicoKeys.exe build failed' }
    if ($Test) {
        & $csc /target:exe /main:PicoKeys.Tests /out:obj\Tests.exe @options Tests.cs
        if ($LASTEXITCODE) { throw 'Test build failed' }
        & .\obj\Tests.exe
        if ($LASTEXITCODE) { throw 'Tests failed' }
    }
} finally { Pop-Location }
