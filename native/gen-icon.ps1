$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore, WindowsBase
$out = Join-Path $PSScriptRoot 'app.ico'
$source = Join-Path $PSScriptRoot '..\android\netstack\share\brand.svg'
[xml]$document = [IO.File]::ReadAllText($source)
$svg = $document.DocumentElement
if ($svg.viewBox -ne '0 0 64 64') { throw 'Expected 64-unit brand artwork' }

# The shared mark uses only paths, a circle and a two-stop gradient.
# WPF parses the SVG path commands directly, with no browser or image package.
$g = $svg.defs.linearGradient
$gradient = [Windows.Media.LinearGradientBrush]::new()
$gradient.StartPoint = [Windows.Point]::Parse("$($g.x1),$($g.y1)")
$gradient.EndPoint = [Windows.Point]::Parse("$($g.x2),$($g.y2)")
foreach ($stop in $g.stop) {
  $gradient.GradientStops.Add([Windows.Media.GradientStop]::new(
    [Windows.Media.ColorConverter]::ConvertFromString($stop.'stop-color'), [double]$stop.offset))
}
$sizes = @(16,20,24,28,32,40,48,64,128,256)
$pngs = @()
foreach ($s in $sizes) {
  $visual = [Windows.Media.DrawingVisual]::new()
  $dc = $visual.RenderOpen()
  $dc.PushTransform([Windows.Media.ScaleTransform]::new($s/64.0,$s/64.0))
  foreach ($item in $svg.path) {
    $pen = $null
    $fill = $null
    if ($item.fill -eq 'url(#g)') { $fill = $gradient }
    elseif ($item.fill -ne 'none') { throw 'Unexpected brand fill' }
    if ($item.stroke) {
      $pen = [Windows.Media.Pen]::new([Windows.Media.Brush]$item.stroke,[double]$item.'stroke-width')
      $pen.StartLineCap = $pen.EndLineCap = 'Round'
    }
    $dc.DrawGeometry($fill,$pen,[Windows.Media.Geometry]::Parse($item.d))
  }
  $dot = $svg.circle
  $dc.DrawEllipse([Windows.Media.Brush]$dot.fill,$null,[Windows.Point]::new($dot.cx,$dot.cy),$dot.r,$dot.r)
  $dc.Pop()
  $dc.Close()
  $bmp = [Windows.Media.Imaging.RenderTargetBitmap]::new($s,$s,96,96,[Windows.Media.PixelFormats]::Pbgra32)
  $bmp.Render($visual)
  $encoder = [Windows.Media.Imaging.PngBitmapEncoder]::new()
  $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($bmp))
  $ms = [IO.MemoryStream]::new()
  $encoder.Save($ms)
  $pngs += ,$ms.ToArray()
  $ms.Dispose()
}

# write ICO container (PNG-compressed entries, Vista+)
$fs = [System.IO.File]::Create($out)
$bw = New-Object System.IO.BinaryWriter($fs)
$bw.Write([UInt16]0)
$bw.Write([UInt16]1)
$bw.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
  $s = $sizes[$i]
  $bw.Write([Byte]($(if ($s -ge 256) { 0 } else { $s })))
  $bw.Write([Byte]($(if ($s -ge 256) { 0 } else { $s })))
  $bw.Write([Byte]0)
  $bw.Write([Byte]0)
  $bw.Write([UInt16]1)
  $bw.Write([UInt16]32)
  $bw.Write([UInt32]$pngs[$i].Length)
  $bw.Write([UInt32]$offset)
  $offset += $pngs[$i].Length
}
foreach ($p in $pngs) { $bw.Write($p) }
$bw.Close(); $fs.Close()
Write-Host "app.ico: $([math]::Round((Get-Item $out).Length/1KB,1)) KB, $($sizes.Count) sizes"
