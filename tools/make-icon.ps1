# -AppIcon writes res/monilux.ico (kept in git). -TrayOut <folder> writes the one-colour
# tray icons and tray-icons.rc there; the build does this. -SetupOut <file> draws the picture
# beside the first and the last page of the installer; tools/package.ps1 does this.
# -StoreOut <folder> draws the pictures of the Store package.
# Art: a sun (day) or crescent (night) rising over a slider with a ring knob.
param([switch]$AppIcon, [string]$TrayOut, [string]$SetupOut, [string]$StoreOut)

Add-Type -AssemblyName System.Drawing
$ErrorActionPreference = 'Stop'

function New-Color($hex) { [System.Drawing.ColorTranslator]::FromHtml($hex) }
function New-Brush($hex) { [System.Drawing.SolidBrush]::new((New-Color $hex)) }
function New-Pen($hex, $width) {
    $pen = [System.Drawing.Pen]::new((New-Color $hex), [single]$width)
    $pen.StartCap = 'Round'; $pen.EndCap = 'Round'
    $pen
}
function Add-Rays($g, $pen, $cx, $cy, $from, $to, $angles) {
    foreach ($a in $angles) {
        $r = $a * [math]::PI / 180
        $g.DrawLine($pen, [single]($cx + $from * [math]::Cos($r)), [single]($cy + $from * [math]::Sin($r)),
                          [single]($cx + $to * [math]::Cos($r)), [single]($cy + $to * [math]::Sin($r)))
    }
}

$appArt = {
    param($g)
    $tile = [System.Drawing.Drawing2D.GraphicsPath]::new()
    $tile.AddArc(8, 8, 112, 112, 180, 90); $tile.AddArc(136, 8, 112, 112, 270, 90)
    $tile.AddArc(136, 136, 112, 112, 0, 90); $tile.AddArc(8, 136, 112, 112, 90, 90)
    $tile.CloseFigure()
    $fill = [System.Drawing.Drawing2D.LinearGradientBrush]::new(
        [System.Drawing.Rectangle]::new(8, 8, 240, 240), (New-Color '#4C1D95'), (New-Color '#F97316'), [single]90)
    $g.FillPath($fill, $tile)
    $g.FillPie((New-Brush '#FFD166'), 60, 90, 136, 136, 180, 180)
    Add-Rays $g (New-Pen '#FFD166' 18) 128 158 90 110 @(210, 240, 270, 300, 330)
    $g.DrawLine((New-Pen '#FFFFFF' 26), 44, 174, 212, 174)
    $g.FillEllipse((New-Brush '#FFFFFF'), 128, 142, 64, 64)
    $g.FillEllipse((New-Brush '#D9622B'), 146, 160, 28, 28)
}

# Tray forms use heavier strokes so that they survive 16 px.
function New-TrayArt($ink, [bool]$night, [int]$step) {
    # the knob centre travels along the line: step 0 .. 10
    $knob = 60 + 13.6 * $step
    {
        param($g)
        if ($night) {
            $moon = [System.Drawing.Drawing2D.GraphicsPath]::new()
            $moon.AddEllipse(48, 4, 172, 172)
            $cut = [System.Drawing.Drawing2D.GraphicsPath]::new()
            $cut.AddEllipse(116, -22, 148, 148)
            $region = [System.Drawing.Region]::new($moon)
            $region.Exclude($cut)
            $region.Intersect([System.Drawing.Rectangle]::new(0, 0, 256, 160))
            $g.FillRegion((New-Brush $ink), $region)
        } else {
            $g.FillPie((New-Brush $ink), 52, 74, 152, 152, 180, 180)
            Add-Rays $g (New-Pen $ink 26) 128 150 102 126 @(210, 270, 330)
        }
        $g.DrawLine((New-Pen $ink 34), 20, 192, 236, 192)
        $g.FillEllipse((New-Brush $ink), [single]($knob - 40), 152, 80, 80)
        # a real hole, so the taskbar shows through
        $g.CompositingMode = 'SourceCopy'
        $g.FillEllipse([System.Drawing.SolidBrush]::new([System.Drawing.Color]::Transparent), [single]($knob - 17), 175, 34, 34)
    }.GetNewClosure()
}

function Save-Icon($draw, [int[]]$sizes, $path) {
    $art = [System.Drawing.Bitmap]::new(256, 256)
    $g = [System.Drawing.Graphics]::FromImage($art)
    $g.SmoothingMode = 'AntiAlias'
    & $draw $g
    $g.Dispose()

    $images = foreach ($size in $sizes) {
        $small = [System.Drawing.Bitmap]::new($size, $size)
        $g = [System.Drawing.Graphics]::FromImage($small)
        $g.InterpolationMode = 'HighQualityBicubic'
        $g.PixelOffsetMode = 'HighQuality'
        $g.DrawImage($art, 0, 0, $size, $size)
        $g.Dispose()
        $stream = [System.IO.MemoryStream]::new()
        $small.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
        $small.Dispose()
        , $stream.ToArray()
    }

    $out = [System.IO.MemoryStream]::new()
    $w = [System.IO.BinaryWriter]::new($out)
    $w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    for ($i = 0; $i -lt $sizes.Count; $i++) {
        $dim = [byte]($sizes[$i] % 256)
        $w.Write($dim); $w.Write($dim); $w.Write([byte]0); $w.Write([byte]0)
        $w.Write([uint16]1); $w.Write([uint16]32)
        $w.Write([uint32]$images[$i].Length); $w.Write([uint32]$offset)
        $offset += $images[$i].Length
    }
    foreach ($image in $images) { $w.Write([byte[]]$image) }
    $w.Flush()
    [System.IO.File]::WriteAllBytes($path, $out.ToArray())
    $art.Dispose()
}

if ($AppIcon) { Save-Icon $appArt @(16, 20, 24, 32, 40, 48, 64, 256) (Join-Path $PSScriptRoot '..\res\monilux.ico') }
if ($SetupOut) {
    # Twice the size of its place, so that it stays sharp on scaled screens.
    $width = 328; $height = 628; $tile = 208
    $side = [System.Drawing.Bitmap]::new($width, $height, [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [System.Drawing.Graphics]::FromImage($side)
    $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'Half'; $g.TextRenderingHint = 'AntiAlias'
    $area = [System.Drawing.Rectangle]::new(0, 0, $width, $height)
    $g.FillRectangle([System.Drawing.Drawing2D.LinearGradientBrush]::new($area, (New-Color '#17132B'), (New-Color '#2A1B4F'), [single]90), $area)
    $before = $g.Save()
    $g.TranslateTransform([single](($width - $tile) / 2), 150)
    $g.ScaleTransform([single]($tile / 256), [single]($tile / 256))
    & $appArt $g
    $g.Restore($before)
    $middle = [System.Drawing.StringFormat]::new(); $middle.Alignment = 'Center'
    $font = [System.Drawing.Font]::new('Segoe UI Semibold', 44, [System.Drawing.GraphicsUnit]::Pixel)
    $g.DrawString('Monilux', $font, (New-Brush '#FFFFFF'), [System.Drawing.RectangleF]::new(0, 380, $width, 70), $middle)
    $g.Dispose()
    $side.Save($SetupOut, [System.Drawing.Imaging.ImageFormat]::Bmp)
    $side.Dispose()
}
if ($StoreOut) {
    New-Item -ItemType Directory -Force $StoreOut | Out-Null
    # The picture fills "share" of the square; the rest stays clear.
    function Save-Tile([string]$name, [int]$size, [double]$share) {
        $tile = [System.Drawing.Bitmap]::new($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $g = [System.Drawing.Graphics]::FromImage($tile)
        $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'Half'
        $g.TranslateTransform([single]($size * (1 - $share) / 2), [single]($size * (1 - $share) / 2))
        $g.ScaleTransform([single]($size * $share / 256), [single]($size * $share / 256))
        & $appArt $g
        $g.Dispose()
        $tile.Save((Join-Path $StoreOut $name), [System.Drawing.Imaging.ImageFormat]::Png)
        $tile.Dispose()
    }
    foreach ($scale in 100, 125, 150, 200, 400) {
        Save-Tile "StoreLogo.scale-$scale.png" ([math]::Round(50 * $scale / 100)) 1
        Save-Tile "Square44x44Logo.scale-$scale.png" ([math]::Round(44 * $scale / 100)) 1
        Save-Tile "Square150x150Logo.scale-$scale.png" ([math]::Round(150 * $scale / 100)) 0.66
    }
    # The taskbar and the Start list: without a plate behind them, on dark and on light.
    foreach ($size in 16, 20, 24, 30, 32, 36, 40, 48, 60, 64, 72, 80, 96, 256) {
        foreach ($form in '', '_altform-unplated', '_altform-lightunplated') { Save-Tile "Square44x44Logo.targetsize-$size$form.png" $size 1 }
    }
}
if (-not $TrayOut) { return }

# "dark" and "light" name the taskbar the icon is for. Resource ids follow tray_icon_index().
$tray = Join-Path $TrayOut 'tray'
New-Item -ItemType Directory -Force $tray | Out-Null
$lines = @()
$id = 200
foreach ($night in $false, $true) {
    foreach ($taskbar in @(@{ Name = 'dark'; Ink = '#FFFFFF' }, @{ Name = 'light'; Ink = '#111111' })) {
        foreach ($step in 0..10) {
            $name = '{0}-{1}-{2:00}.ico' -f ($(if ($night) { 'night' } else { 'day' })), $taskbar.Name, $step
            Save-Icon (New-TrayArt $taskbar.Ink $night $step) @(16, 20, 24, 32) (Join-Path $tray $name)
            $lines += '{0} ICON "tray/{1}"' -f $id++, $name
        }
    }
}
Set-Content (Join-Path $TrayOut 'tray-icons.rc') $lines -Encoding Ascii
