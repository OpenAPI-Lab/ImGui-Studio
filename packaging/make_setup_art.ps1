param(
    [Parameter(Mandatory)][string]$Logo,
    [Parameter(Mandatory)][string]$Destination,
    [Parameter(Mandatory)][string]$Header,
    [Parameter(Mandatory)][string]$Tabler,
    [Parameter(Mandatory)][string]$GlyphMap,
    [Parameter(Mandatory)][string]$Symbols
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$canvas = [Drawing.Bitmap]::new(328, 628, [Drawing.Imaging.PixelFormat]::Format24bppRgb)
$paint = [Drawing.Graphics]::FromImage($canvas)
$brand = [Drawing.Image]::FromFile($Logo)
try {
    $paint.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $paint.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $rect = [Drawing.Rectangle]::new(0, 0, $canvas.Width, $canvas.Height)
    $fill = [Drawing.Drawing2D.LinearGradientBrush]::new(
        $rect, [Drawing.Color]::FromArgb(24, 27, 55), [Drawing.Color]::FromArgb(12, 17, 31), 75.0)
    try { $paint.FillRectangle($fill, $rect) } finally { $fill.Dispose() }

    # Draw the overlapping violet ribbons on the setup background. The original logo is drawn once at its own aspect ratio.
    for ($layer = 0; $layer -lt 5; $layer++) {
        $path = [Drawing.Drawing2D.GraphicsPath]::new()
        $lift = 7 * $layer
        $path.AddBezier(-20, (462 + $lift), 90, (445 + $lift), 155, (602 - $lift), 353, (394 + $lift))
        $path.AddBezier(353, (394 + $lift), 198, (606 + $lift), 85, (492 + $lift), -20, (462 + $lift))
        $path.CloseFigure()
        $brush = [Drawing.Drawing2D.LinearGradientBrush]::new(
            $rect, [Drawing.Color]::FromArgb(20, 45, 91, 255), [Drawing.Color]::FromArgb(74, 176, 64, 255), 18.0)
        try { $paint.FillPath($brush, $path) } finally { $brush.Dispose(); $path.Dispose() }
    }
    $logoWidth = 258
    $logoHeight = [int][Math]::Round($logoWidth * $brand.Height / $brand.Width)
    $paint.DrawImage($brand, [int](($canvas.Width - $logoWidth) / 2), 120, $logoWidth, $logoHeight)
    $canvas.Save($Destination, [Drawing.Imaging.ImageFormat]::Bmp)

    $banner = [Drawing.Bitmap]::new(150, 57, [Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $bannerPaint = [Drawing.Graphics]::FromImage($banner)
    try {
        $bannerPaint.Clear([Drawing.Color]::FromArgb(13, 19, 33))
        $bannerPaint.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $height = 38
        $width = [int][Math]::Round($height * $brand.Width / $brand.Height)
        $bannerPaint.DrawImage($brand, 19, 9, $width, $height)
        $banner.Save($Header, [Drawing.Imaging.ImageFormat]::Bmp)
    } finally { $bannerPaint.Dispose(); $banner.Dispose() }

    $icons = [Drawing.Text.PrivateFontCollection]::new()
    try {
        $icons.AddFontFile($Tabler)
        $font = [Drawing.Font]::new($icons.Families[0], 39, [Drawing.FontStyle]::Regular, [Drawing.GraphicsUnit]::Pixel)
        $color = [Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(180, 162, 255))
        $mapping = Get-Content -Raw -LiteralPath $GlyphMap
        $codepoint = {
            param([string]$Name)
            $match = [regex]::Match($mapping, ('(?m)^STUDIO_GLYPH\(' + $Name + ', "[^"]+", (0x[0-9a-fA-F]+)\)'))
            if (!$match.Success) { throw "Setup glyph $Name is missing from the shared map." }
            [char][Convert]::ToInt32($match.Groups[1].Value.Substring(2), 16)
        }
        $headings = [ordered]@{ license = 'FileText'; components = 'Layers'; location = 'Folder'; progress = 'Download' }
        try {
            foreach ($entry in $headings.GetEnumerator()) {
                $glyph = & $codepoint $entry.Value
                $bitmap = [Drawing.Bitmap]::new(150, 57, [Drawing.Imaging.PixelFormat]::Format24bppRgb)
                $surface = [Drawing.Graphics]::FromImage($bitmap)
                try {
                    $surface.Clear([Drawing.Color]::FromArgb(13, 19, 33))
                    $surface.TextRenderingHint = [Drawing.Text.TextRenderingHint]::AntiAliasGridFit
                    $surface.DrawString([string]$glyph, $font, $color, 21, 7)
                    $file = Join-Path ([IO.Path]::GetDirectoryName($Header)) ("setup-$($entry.Key).bmp")
                    $bitmap.Save($file, [Drawing.Imaging.ImageFormat]::Bmp)
                } finally { $surface.Dispose(); $bitmap.Dispose() }
            }
        } finally { $font.Dispose(); $color.Dispose() }
        $entries = @([regex]::Matches((Get-Content -Raw -LiteralPath $Symbols), '(?m)^SETUP_SYMBOL\((\w+)\)') |
            ForEach-Object { $_.Groups[1].Value })
        $tile = 64
        $atlas = [Drawing.Bitmap]::new(($tile * $entries.Count), $tile, [Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $surface = [Drawing.Graphics]::FromImage($atlas)
        $font = [Drawing.Font]::new($icons.Families[0], 55, [Drawing.FontStyle]::Regular, [Drawing.GraphicsUnit]::Pixel)
        try {
            $surface.Clear([Drawing.Color]::Transparent)
            $surface.TextRenderingHint = [Drawing.Text.TextRenderingHint]::AntiAliasGridFit
            for ($idx = 0; $idx -lt $entries.Count; ++$idx) {
                $glyph = & $codepoint $entries[$idx]
                $size = $surface.MeasureString([string]$glyph, $font)
                $surface.DrawString([string]$glyph, $font, [Drawing.Brushes]::White,
                    ($idx * $tile + ($tile - $size.Width) / 2), (($tile - $size.Height) / 2))
            }
            $atlas.Save((Join-Path ([IO.Path]::GetDirectoryName($Header)) 'setup-symbols.png'), [Drawing.Imaging.ImageFormat]::Png)
        } finally { $font.Dispose(); $surface.Dispose(); $atlas.Dispose() }
    } finally { $icons.Dispose() }
} finally {
    $brand.Dispose()
    $paint.Dispose()
    $canvas.Dispose()
}
