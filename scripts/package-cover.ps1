param(
    [Parameter(Mandatory)][string]$Renders,
    [string]$Output = 'docs/assets/social-preview.jpg'
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$root = Split-Path $PSScriptRoot -Parent
$catalog = Get-Content -LiteralPath "$root/plugins.json" -Raw -Encoding UTF8 | ConvertFrom-Json
$rendersPath = [IO.Path]::GetFullPath($Renders)
$outputPath = [IO.Path]::GetFullPath($Output)
$small = @(
    @{ Slug='pixel-dither';   Zh='像素抖动'; En='Pixel Dither';  X=428; Y=174; Width=258; Height=168; Matte='#f1f1ec' }
    @{ Slug='long-shadow';    Zh='长投影';   En='Long Shadow';   X=701; Y=174; Width=258; Height=168; Matte='#f4c9bd' }
    @{ Slug='channel-blur';   Zh='通道模糊'; En='Channel Blur';  X=974; Y=174; Width=258; Height=168; Matte='#f1f1ec' }
    @{ Slug='saber';          Zh='能量光束'; En='Saber';         X=428; Y=384; Width=258; Height=168; Matte='#101020' }
    @{ Slug='shine';          Zh='放射光束'; En='Shine';         X=701; Y=384; Width=258; Height=168; Matte='#101020' }
    @{ Slug='ascii-dither';   Zh='字符抖动'; En='ASCII Dither';  X=974; Y=384; Width=258; Height=168; Matte='#f1f1ec' }
)
foreach ($tile in $small) {
    foreach ($suffix in @('after')) {
        $path = Join-Path $rendersPath "$($tile.Slug)-$suffix.png"
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing plugin render: $($tile.Slug)-$suffix" }
    }
}
foreach ($name in @('deep-glow-before','deep-glow-after')) {
    $path = Join-Path $rendersPath "$name.png"
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing comparison render: $name" }
}

function Color([string]$hex) { [Drawing.ColorTranslator]::FromHtml($hex) }
function RoundRect($g, $brush, [single]$x, [single]$y, [single]$w, [single]$h, [single]$r) {
    $path = [Drawing.Drawing2D.GraphicsPath]::new()
    $d = $r * 2
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    $g.FillPath($brush, $path)
    $path.Dispose()
}

$cover = [Drawing.Bitmap]::new(1280,640,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
$graphics = [Drawing.Graphics]::FromImage($cover)
$graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$graphics.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::HighQuality
$graphics.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
$graphics.TextRenderingHint = [Drawing.Text.TextRenderingHint]::AntiAliasGridFit
$type = [Drawing.StringFormat]::GenericTypographic
$ink = [Drawing.SolidBrush]::new((Color '#101010'))
$muted = [Drawing.SolidBrush]::new((Color '#5f5f55'))
$accent = [Drawing.SolidBrush]::new((Color '#d8f84e'))
$rule = [Drawing.Pen]::new((Color '#b8b8ae'),1)
$border = [Drawing.Pen]::new((Color '#d2d2c9'),1)
$splitPen = [Drawing.Pen]::new((Color '#f6f7f2'),3)
$splitShadow = [Drawing.Pen]::new((Color '#101010'),6)
$display = [Drawing.Font]::new('Segoe UI',86,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
$heading = [Drawing.Font]::new('Microsoft YaHei UI',29,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
$label = [Drawing.Font]::new('Microsoft YaHei UI',18,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
$descriptor = [Drawing.Font]::new('Consolas',19,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
$mono = [Drawing.Font]::new('Consolas',15,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
$badgeFont = [Drawing.Font]::new('Microsoft YaHei UI',14,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
$resources = @($graphics,$type,$ink,$muted,$accent,$rule,$border,$splitPen,$splitShadow,$display,$heading,$label,$descriptor,$mono,$badgeFont)

function Write-Title([string]$text, $font, $brush, [single]$x, [single]$y) {
    $graphics.DrawString($text,$font,$brush,$x,$y,$type)
}
function Write-Right([string]$text, $font, $brush, [single]$right, [single]$y) {
    $width = $graphics.MeasureString($text,$font,[Drawing.PointF]::Empty,$type).Width
    Write-Title $text $font $brush ($right-$width) $y
}

try {
    $graphics.Clear((Color '#f1f1ec'))
    Write-Title 'THREE_LEI' $mono $ink 48 25
    Write-Right 'WINDOWS X64 / MIT' $mono $muted 1232 25
    Write-Title 'AE → PS' $display $ink 46 43
    Write-Title "$($catalog.Count) 款 Photoshop 原生滤镜" $heading $ink 428 66
    Write-Title "$($catalog.Count) native Photoshop filters" $descriptor $muted 428 106
    $graphics.FillRectangle($accent,48,141,132,6)
    $graphics.FillRectangle($ink,48,141,13,6)
    $graphics.DrawLine($rule,48,157,1231,157)

    # Main tile: one real filter, split between original and effected render.
    $main = [Drawing.Rectangle]::new(48,174,366,378)
    $before = [Drawing.Image]::FromFile((Join-Path $rendersPath 'deep-glow-before.png'))
    $after = [Drawing.Image]::FromFile((Join-Path $rendersPath 'deep-glow-after.png'))
    try {
        $scale = [Math]::Max($main.Width / $before.Width, $main.Height / $before.Height)
        $cropWidth = $main.Width / $scale
        $cropHeight = $main.Height / $scale
        $sx = ($before.Width - $cropWidth) / 2
        $sy = ($before.Height - $cropHeight) / 2
        $half = [int]($main.Width / 2)
        $leftDest = [Drawing.Rectangle]::new($main.X,$main.Y,$half,$main.Height)
        $rightDest = [Drawing.Rectangle]::new($main.X+$half,$main.Y,$main.Width-$half,$main.Height)
        $leftSource = [Drawing.RectangleF]::new($sx,$sy,$cropWidth/2,$cropHeight)
        $rightSource = [Drawing.RectangleF]::new($sx+$cropWidth/2,$sy,$cropWidth/2,$cropHeight)
        $graphics.DrawImage($before,$leftDest,[single]$leftSource.X,[single]$leftSource.Y,[single]$leftSource.Width,[single]$leftSource.Height,[Drawing.GraphicsUnit]::Pixel)
        $graphics.DrawImage($after,$rightDest,[single]$rightSource.X,[single]$rightSource.Y,[single]$rightSource.Width,[single]$rightSource.Height,[Drawing.GraphicsUnit]::Pixel)
        $lineX = $main.X + $main.Width/2
        $graphics.DrawLine($splitShadow,$lineX,$main.Y+1,$lineX,$main.Bottom-1)
        $graphics.DrawLine($splitPen,$lineX,$main.Y+1,$lineX,$main.Bottom-1)
        $graphics.FillEllipse([Drawing.SolidBrush]::new((Color '#101010')),$lineX-9,$main.Y+$main.Height/2-9,18,18)
        $graphics.FillEllipse([Drawing.SolidBrush]::new((Color '#f6f7f2')),$lineX-6,$main.Y+$main.Height/2-6,12,12)
        $graphics.DrawRectangle($border,$main.X,$main.Y,$main.Width-1,$main.Height-1)
        $tagBrush = [Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(205,16,18,22))
        RoundRect $graphics $tagBrush ($main.X+12) ($main.Y+12) 148 28 6
        $tagBrush.Dispose()
        Write-Title '对比视图 / COMPARE' $badgeFont ([Drawing.SolidBrush]::new((Color '#f6f7f2'))) ($main.X+22) ($main.Y+18)
    } finally {
        $before.Dispose(); $after.Dispose()
    }
    Write-Title '深度发光对比' $label $ink $main.X ($main.Bottom+7)
    $cw = $graphics.MeasureString('深度发光对比',$label,[Drawing.PointF]::Empty,$type).Width
    Write-Title 'Deep Glow Compare' $mono $muted ($main.X+$cw+12) ($main.Bottom+10)

    foreach ($tile in $small) {
        $rect = [Drawing.Rectangle]::new($tile.X,$tile.Y,$tile.Width,$tile.Height)
        $image = [Drawing.Image]::FromFile((Join-Path $rendersPath "$($tile.Slug)-after.png"))
        $matte = [Drawing.SolidBrush]::new((Color $tile.Matte))
        $sampling = [Drawing.Imaging.ImageAttributes]::new()
        try {
            $sampling.SetWrapMode([Drawing.Drawing2D.WrapMode]::TileFlipXY)
            $graphics.FillRectangle($matte,$rect)
            $scale = [Math]::Min($image.Width/$rect.Width,$image.Height/$rect.Height)
            $cropWidth = [single]($rect.Width*$scale)
            $cropHeight = [single]($rect.Height*$scale)
            $graphics.DrawImage($image,$rect,[single](($image.Width-$cropWidth)/2),
                [single](($image.Height-$cropHeight)/2),$cropWidth,$cropHeight,[Drawing.GraphicsUnit]::Pixel,$sampling)
            $graphics.DrawRectangle($border,$rect.X,$rect.Y,$rect.Width-1,$rect.Height-1)
        } finally {
            $sampling.Dispose(); $matte.Dispose(); $image.Dispose()
        }
        $captionY = $rect.Bottom+7
        Write-Title $tile.Zh $label $ink $rect.X $captionY
        $captionWidth = $graphics.MeasureString($tile.Zh,$label,[Drawing.PointF]::Empty,$type).Width
        Write-Title $tile.En $mono $muted ($rect.X+$captionWidth+12) ($captionY+3)
    }

    $graphics.DrawLine($rule,48,600,1231,600)
    Write-Title 'AE-TO-PS-PLUGINS' $mono $muted 48 611
    Write-Right 'THREE-LEI.CN' $mono $muted 1232 611
    New-Item -ItemType Directory -Path (Split-Path $outputPath -Parent) -Force | Out-Null
    $encoder = [Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object MimeType -eq 'image/jpeg'
    $quality = [Drawing.Imaging.EncoderParameters]::new(1)
    try {
        $quality.Param[0] = [Drawing.Imaging.EncoderParameter]::new([Drawing.Imaging.Encoder]::Quality,[long]94)
        $cover.Save($outputPath,$encoder,$quality)
    } finally { $quality.Dispose() }
} finally {
    foreach ($resource in $resources) { $resource.Dispose() }
    $cover.Dispose()
}
"PASS: bilingual 1280×640 cover with Deep Glow comparison and $($small.Count) plugin renders."
