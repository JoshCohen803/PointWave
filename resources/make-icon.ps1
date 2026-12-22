param($out, [int]$size = 1024)
Add-Type -AssemblyName System.Drawing
$bmp = New-Object Drawing.Bitmap $size, $size
$g = [Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = 'AntiAlias'
$g.Clear([Drawing.Color]::Transparent)
$s = $size / 1024.0
function RR($x, $y, $w, $h, $r) {
  $p = New-Object Drawing.Drawing2D.GraphicsPath
  $d = 2 * $r
  $p.AddArc($x, $y, $d, $d, 180, 90); $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
  $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
  $p.CloseFigure(); return $p
}
# Tile
$m = 48 * $s; $tile = RR $m $m ($size - 2*$m) ($size - 2*$m) (220 * $s)
$grad = New-Object Drawing.Drawing2D.LinearGradientBrush ([Drawing.PointF]::new($m, $m)), ([Drawing.PointF]::new($size - $m, $size - $m)), ([Drawing.Color]::FromArgb(255, 47, 116, 201)), ([Drawing.Color]::FromArgb(255, 18, 52, 104))
$g.FillPath($grad, $tile)
# Soft top highlight
$hl = New-Object Drawing.Drawing2D.LinearGradientBrush ([Drawing.PointF]::new(0, $m)), ([Drawing.PointF]::new(0, $size - $m + 1)), ([Drawing.Color]::FromArgb(70, 255, 255, 255)), ([Drawing.Color]::FromArgb(0, 255, 255, 255))
$g.FillPath($hl, $tile)
# Waveform bars (symmetric), with the tallest bar as the "point"
$heights = @(0.18, 0.34, 0.56, 0.30, 0.78, 0.46, 0.62, 0.26, 0.40, 0.16)
$bw = 46 * $s; $gap = 26 * $s
$total = $heights.Count * $bw + ($heights.Count - 1) * $gap
$x = ($size - $total) / 2; $cy = $size / 2; $maxH = 600 * $s
$white = New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255, 255, 255, 255))
$red = New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255, 226, 40, 48))   # The Point logo red, for the tallest bar
foreach ($h in $heights) {
  $bh = [Math]::Max($bw, $h * $maxH)
  $p = RR $x ($cy - $bh / 2) $bw $bh ($bw / 2)
  $g.FillPath($(if ($h -eq 0.78) { $red } else { $white }), $p)
  $x += $bw + $gap
}
$bmp.Save($out, [Drawing.Imaging.ImageFormat]::Png)
