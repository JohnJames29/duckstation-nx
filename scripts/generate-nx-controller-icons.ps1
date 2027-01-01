# SPDX-License-Identifier: GPL-3.0-or-later
# Pure vector Nintendo Switch controller outline generator directly matching
# the approved hand-drawn silhouettes (Pro, Paired Vertical Joy-Con,
# Horizontal Left & Right Joy-Con, and Handheld Mode).
#
# Outputs:
#   - 8 pure-white tintable straight-RGBA hollow outline PNGs in data/resources/nx/controllers/
#   - Matching reference SVGs in extras/controller-vectors/ (outside RomFS)
#   - Optional hollow-outline contact sheet in $PreviewPath

param(
    [string]$PreviewPath = ""
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot = Split-Path -Parent $ScriptDir
$OutPngDir = Join-Path $RepoRoot "data\resources\nx\controllers"
$OutSvgDir = Join-Path $RepoRoot "extras\controller-vectors"

New-Item -ItemType Directory -Force -Path $OutPngDir | Out-Null
New-Item -ItemType Directory -Force -Path $OutSvgDir | Out-Null

# Remove legacy AI-generated PNGs and prior two-layer filled PNGs
Get-ChildItem $OutPngDir -File | Where-Object {
    $_.Name -like "ctrl_*.png" -or $_.Name -like "*_body.png" -or $_.Name -like "*_lines.png"
} | Remove-Item -Force

$SS = 4 # 4x supersample for silky anti-aliased outlines at small sizes

function New-Canvas([int]$W, [int]$H) {
    $bmp = New-Object System.Drawing.Bitmap ($W * $SS), ($H * $SS), ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.ScaleTransform([float]$SS, [float]$SS)
    return @{ Bmp = $bmp; G = $g; W = $W; H = $H }
}

function Save-LayerPng($Canvas, [string]$Name) {
    $Canvas.G.Dispose()
    $out = New-Object System.Drawing.Bitmap $Canvas.W, $Canvas.H, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($out)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.DrawImage($Canvas.Bmp, (New-Object System.Drawing.Rectangle 0, 0, $Canvas.W, $Canvas.H))
    $g.Dispose()
    $Canvas.Bmp.Dispose()

    # Force pure-white RGB on every non-transparent pixel so ImGui tinting multiplies cleanly
    $rect = New-Object System.Drawing.Rectangle 0, 0, $out.Width, $out.Height
    $bd = $out.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::ReadWrite, $out.PixelFormat)
    $bytes = [Math]::Abs($bd.Stride) * $out.Height
    $buf = New-Object byte[] $bytes
    [System.Runtime.InteropServices.Marshal]::Copy($bd.Scan0, $buf, 0, $bytes)
    for ($i = 0; $i -lt $bytes; $i += 4) {
        if ($buf[$i + 3] -gt 0) {
            $buf[$i] = 255; $buf[$i + 1] = 255; $buf[$i + 2] = 255
        } else {
            $buf[$i] = 0; $buf[$i + 1] = 0; $buf[$i + 2] = 0
        }
    }
    [System.Runtime.InteropServices.Marshal]::Copy($buf, 0, $bd.Scan0, $bytes)
    $out.UnlockBits($bd)

    $path = Join-Path $OutPngDir $Name
    $out.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $out.Dispose()
}

function New-WhitePen([float]$Width) {
    $pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::White), $Width
    $pen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $pen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
    $pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
    return $pen
}

function Build-ProPath {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    # Smooth symmetric Nintendo Switch Pro Controller contour (352 x 256)
    $p.StartFigure()
    $p.AddBezier(96, 26,  148, 22,  204, 22,  256, 26)      # Top bridge
    $p.AddBezier(256, 26, 286, 29,  298, 52,  307, 90)      # Right upper shoulder
    $p.AddBezier(307, 90, 322, 134, 336, 184, 330, 214)     # Right outer grip curve
    $p.AddBezier(330, 214, 325, 240, 292, 244, 274, 224)    # Right grip rounded tip
    $p.AddBezier(274, 224, 260, 206, 250, 186, 240, 174)    # Right inner grip curve
    $p.AddBezier(240, 174, 210, 170, 142, 170, 112, 174)    # Shallow bottom arch
    $p.AddBezier(112, 174, 102, 186, 92, 206, 78, 224)      # Left inner grip curve
    $p.AddBezier(78, 224, 60, 244, 27, 240, 22, 214)        # Left grip rounded tip
    $p.AddBezier(22, 214, 16, 184, 30, 134, 45, 90)         # Left outer grip curve
    $p.AddBezier(45, 90,  54, 52,   66, 29,   96, 26)       # Left upper shoulder
    $p.CloseFigure()
    return $p
}

function Build-VerticalJoyConPath([float]$X0, [float]$W, [float]$Y0, [float]$H, [bool]$IsLeft) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $rt = 40.0
    $rb = 44.0
    $x1 = $X0 + $W
    $y1 = $Y0 + $H
    $p.StartFigure()
    if ($IsLeft) {
        $p.AddLine($x1, $Y0, $X0 + $rt, $Y0)
        $p.AddArc($X0, $Y0, $rt * 2, $rt * 2, 270, -90)
        $p.AddLine($X0, $Y0 + $rt, $X0, $y1 - $rb)
        $p.AddArc($X0, $y1 - $rb * 2, $rb * 2, $rb * 2, 180, -90)
        $p.AddLine($X0 + $rb, $y1, $x1, $y1)
        $p.AddLine($x1, $y1, $x1, $Y0)
    } else {
        $p.AddLine($X0, $Y0, $x1 - $rt, $Y0)
        $p.AddArc($x1 - $rt * 2, $Y0, $rt * 2, $rt * 2, 270, 90)
        $p.AddLine($x1, $Y0 + $rt, $x1, $y1 - $rb)
        $p.AddArc($x1 - $rb * 2, $y1 - $rb * 2, $rb * 2, $rb * 2, 0, 90)
        $p.AddLine($x1 - $rb, $y1, $X0, $y1)
        $p.AddLine($X0, $y1, $X0, $Y0)
    }
    $p.CloseFigure()
    return $p
}

function Build-HorizontalJoyConPath([float]$X0, [float]$W, [float]$Y0, [float]$H) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $rb = 56.0
    $x1 = $X0 + $W
    $y1 = $Y0 + $H
    $p.StartFigure()
    $p.AddLine($X0, $Y0, $x1, $Y0)
    $p.AddLine($x1, $Y0, $x1, $y1 - $rb)
    $p.AddArc($x1 - $rb * 2, $y1 - $rb * 2, $rb * 2, $rb * 2, 0, 90)
    $p.AddLine($x1 - $rb, $y1, $X0 + $rb, $y1)
    $p.AddArc($X0, $y1 - $rb * 2, $rb * 2, $rb * 2, 90, 90)
    $p.AddLine($X0, $y1 - $rb, $X0, $Y0)
    $p.CloseFigure()
    return $p
}

function Draw-DiamondButtons($G, $Pen, [float]$Cx, [float]$Cy, [float]$Dist, [float]$Radius) {
    $G.DrawEllipse($Pen, $Cx - $Radius, $Cy - $Dist - $Radius, $Radius * 2, $Radius * 2)
    $G.DrawEllipse($Pen, $Cx - $Radius, $Cy + $Dist - $Radius, $Radius * 2, $Radius * 2)
    $G.DrawEllipse($Pen, $Cx - $Dist - $Radius, $Cy - $Radius, $Radius * 2, $Radius * 2)
    $G.DrawEllipse($Pen, $Cx + $Dist - $Radius, $Cy - $Radius, $Radius * 2, $Radius * 2)
}

function Draw-PlusGlyph($G, $Pen, [float]$Cx, [float]$Cy, [float]$Arm) {
    $G.DrawLine($Pen, $Cx - $Arm, $Cy, $Cx + $Arm, $Cy)
    $G.DrawLine($Pen, $Cx, $Cy - $Arm, $Cx, $Cy + $Arm)
}

function Draw-VerticalLeftOutline($G, $PenBody, $PenShoulder, $PenStick, $PenBtn, [float]$X0, [float]$W, [float]$Y0, [float]$StickR, [float]$BtnDist, [float]$BtnR) {
    $G.DrawBezier($PenShoulder, ($X0 + 8), ($Y0 - 1), ($X0 + 22), ($Y0 - 11), ($X0 + 52), ($Y0 - 13), ($X0 + 74), ($Y0 - 6))
    $sx = $X0 + $W * 0.48; $sy = $Y0 + 62
    $G.DrawEllipse($PenStick, $sx - $StickR, $sy - $StickR, $StickR * 2, $StickR * 2)
    Draw-DiamondButtons $G $PenBtn ($X0 + $W * 0.50) ($Y0 + 134) $BtnDist $BtnR
}

function Draw-VerticalRightOutline($G, $PenBody, $PenShoulder, $PenStick, $PenBtn, [float]$X0, [float]$W, [float]$Y0, [float]$StickR, [float]$BtnDist, [float]$BtnR) {
    $x1 = $X0 + $W
    $G.DrawBezier($PenShoulder, ($x1 - 8), ($Y0 - 1), ($x1 - 22), ($Y0 - 11), ($x1 - 52), ($Y0 - 13), ($x1 - 74), ($Y0 - 6))
    Draw-DiamondButtons $G $PenBtn ($X0 + $W * 0.50) ($Y0 + 64) $BtnDist $BtnR
    $sx = $X0 + $W * 0.52; $sy = $Y0 + 134
    $G.DrawEllipse($PenStick, $sx - $StickR, $sy - $StickR, $StickR * 2, $StickR * 2)
}

# ==============================================================================
# 1. NINTENDO SWITCH PRO CONTROLLER (352 x 256) — hollow minimalist outline
# ==============================================================================
$proPath = Build-ProPath
$c = New-Canvas 352 256
$pBody = New-WhitePen 11.5
$pShld = New-WhitePen 9.0
$pSeam = New-WhitePen 8.5
$pStick = New-WhitePen 9.0
$pDpad = New-WhitePen 9.5
$pBtn = New-WhitePen 7.5
# Twin curved L / R shoulder arcs
$c.G.DrawBezier($pShld, 56, 40, 68, 12, 108, 10, 134, 24)
$c.G.DrawBezier($pShld, 296, 40, 284, 12, 244, 10, 218, 24)
# Signature diagonal grip seam lines
$c.G.DrawLine($pSeam, 46, 86, 112, 174)
$c.G.DrawLine($pSeam, 306, 86, 240, 174)
# Outer contour (transparent interior)
$c.G.DrawPath($pBody, $proPath)
# Simplified single-circle left & right analog sticks
$c.G.DrawEllipse($pStick, 96 - 21, 86 - 21, 42, 42)
$c.G.DrawEllipse($pStick, 216 - 21, 146 - 21, 42, 42)
# Clean simplified '+' D-pad cross
Draw-PlusGlyph $c.G $pDpad 128 146 18
# Upper-right 4 ABXY button circles in diamond
Draw-DiamondButtons $c.G $pBtn 260 88 22.0 9.0
$pBody.Dispose(); $pShld.Dispose(); $pSeam.Dispose(); $pStick.Dispose(); $pDpad.Dispose(); $pBtn.Dispose()
Save-LayerPng $c "pro_outline.png"
$proPath.Dispose()

# ==============================================================================
# 2. PAIRED VERTICAL JOY-CON (296 x 256) — hollow minimalist outlines
# ==============================================================================
$jlPath = Build-VerticalJoyConPath 28 94 26 206 $true
$c = New-Canvas 296 256
$pBody = New-WhitePen 11.5; $pShld = New-WhitePen 8.5; $pStick = New-WhitePen 9.0; $pBtn = New-WhitePen 7.5
$c.G.DrawPath($pBody, $jlPath)
Draw-VerticalLeftOutline $c.G $pBody $pShld $pStick $pBtn 28 94 26 19.0 20.0 7.5
$pBody.Dispose(); $pShld.Dispose(); $pStick.Dispose(); $pBtn.Dispose()
Save-LayerPng $c "pair_left_outline.png"
$jlPath.Dispose()

$jrPath = Build-VerticalJoyConPath 174 94 26 206 $false
$c = New-Canvas 296 256
$pBody = New-WhitePen 11.5; $pShld = New-WhitePen 8.5; $pStick = New-WhitePen 9.0; $pBtn = New-WhitePen 7.5
$c.G.DrawPath($pBody, $jrPath)
Draw-VerticalRightOutline $c.G $pBody $pShld $pStick $pBtn 174 94 26 19.0 20.0 7.5
$pBody.Dispose(); $pShld.Dispose(); $pStick.Dispose(); $pBtn.Dispose()
Save-LayerPng $c "pair_right_outline.png"
$jrPath.Dispose()

# ==============================================================================
# 3. INDIVIDUAL HORIZONTAL JOY-CON — LEFT & RIGHT (384 x 144) — hollow outlines
# ==============================================================================
$hPath = Build-HorizontalJoyConPath 18 348 16 108

# 3a. Horizontal RIGHT Joy-Con (hollow Home ring + '+' cross)
$c = New-Canvas 384 144
$pBody = New-WhitePen 10.5; $pShld = New-WhitePen 8.0; $pStick = New-WhitePen 8.5; $pBtn = New-WhitePen 7.5
$c.G.DrawBezier($pShld, 290, 128, 328, 130, 358, 108, 368, 72)
$c.G.DrawPath($pBody, $hPath)
# Hollow Home ring (no filled center dot)
$c.G.DrawEllipse($pBtn, 106 - 11.0, 68 - 11.0, 22, 22)
# Analog stick
$c.G.DrawEllipse($pStick, 174 - 23, 68 - 23, 46, 46)
# 4 ABXY button diamond
Draw-DiamondButtons $c.G $pBtn 272 68 27.0 9.5
# Top-right '+' cross
Draw-PlusGlyph $c.G $pShld 332 38 9.0
$pBody.Dispose(); $pShld.Dispose(); $pStick.Dispose(); $pBtn.Dispose()
Save-LayerPng $c "horiz_right_outline.png"

# 3b. Horizontal LEFT Joy-Con ('-' bar + Capture square)
$c = New-Canvas 384 144
$pBody = New-WhitePen 10.5; $pShld = New-WhitePen 8.0; $pStick = New-WhitePen 8.5; $pBtn = New-WhitePen 7.5
$c.G.DrawBezier($pShld, 94, 128, 56, 130, 26, 108, 16, 72)
$c.G.DrawPath($pBody, $hPath)
# Top-left '-' bar
$c.G.DrawLine($pShld, 46, 38, 66, 38)
# Analog stick
$c.G.DrawEllipse($pStick, 114 - 23, 68 - 23, 46, 46)
# 4 directional button diamond
Draw-DiamondButtons $c.G $pBtn 216 68 27.0 9.5
# Capture square
$c.G.DrawRectangle($pBtn, 276, 58, 19, 19)
$pBody.Dispose(); $pShld.Dispose(); $pStick.Dispose(); $pBtn.Dispose()
Save-LayerPng $c "horiz_left_outline.png"
$hPath.Dispose()

# ==============================================================================
# 4. NINTENDO SWITCH HANDHELD MODE (576 x 256) — hollow minimalist outlines
# ==============================================================================
$c = New-Canvas 576 256
$pBody = New-WhitePen 11.5; $pBezel = New-WhitePen 8.5; $pBump = New-WhitePen 8.0
$c.G.DrawLine($pBump, 116, 20, 146, 20)
$c.G.DrawRectangle($pBody, 102, 26, 372, 206)
$c.G.DrawRectangle($pBezel, 126, 48, 324, 162)
$pBody.Dispose(); $pBezel.Dispose(); $pBump.Dispose()
Save-LayerPng $c "handheld_tablet_outline.png"

$hlPath = Build-VerticalJoyConPath 14 88 26 206 $true
$c = New-Canvas 576 256
$pBody = New-WhitePen 11.5; $pShld = New-WhitePen 8.5; $pStick = New-WhitePen 9.0; $pBtn = New-WhitePen 7.5
$c.G.DrawPath($pBody, $hlPath)
Draw-VerticalLeftOutline $c.G $pBody $pShld $pStick $pBtn 14 88 26 18.0 19.0 7.2
$pBody.Dispose(); $pShld.Dispose(); $pStick.Dispose(); $pBtn.Dispose()
Save-LayerPng $c "handheld_left_outline.png"
$hlPath.Dispose()

$hrPath = Build-VerticalJoyConPath 474 88 26 206 $false
$c = New-Canvas 576 256
$pBody = New-WhitePen 11.5; $pShld = New-WhitePen 8.5; $pStick = New-WhitePen 9.0; $pBtn = New-WhitePen 7.5
$c.G.DrawPath($pBody, $hrPath)
Draw-VerticalRightOutline $c.G $pBody $pShld $pStick $pBtn 474 88 26 18.0 19.0 7.2
$pBody.Dispose(); $pShld.Dispose(); $pStick.Dispose(); $pBtn.Dispose()
Save-LayerPng $c "handheld_right_outline.png"
$hrPath.Dispose()

# ==============================================================================
# Reference SVGs in extras/controller-vectors/ (outside RomFS)
# ==============================================================================
$svgPro = @'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 352 256" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round">
  <path d="M56 40 C68 12 108 10 134 24 M296 40 C284 12 244 10 218 24" stroke-width="9"/>
  <path d="M96 26 C148 22 204 22 256 26 C286 29 298 52 307 90 C322 134 336 184 330 214 C325 240 292 244 274 224 C260 206 250 186 240 174 C210 170 142 170 112 174 C102 186 92 206 78 224 C60 244 27 240 22 214 C16 184 30 134 45 90 C54 52 66 29 96 26 Z" stroke-width="11.5"/>
  <line x1="46" y1="86" x2="112" y2="174" stroke-width="8.5"/>
  <line x1="306" y1="86" x2="240" y2="174" stroke-width="8.5"/>
  <circle cx="96" cy="86" r="21" stroke-width="9"/>
  <circle cx="216" cy="146" r="21" stroke-width="9"/>
  <path d="M110 146 H146 M128 128 V164" stroke-width="9.5"/>
  <circle cx="260" cy="66" r="9" stroke-width="7.5"/><circle cx="260" cy="110" r="9" stroke-width="7.5"/>
  <circle cx="238" cy="88" r="9" stroke-width="7.5"/><circle cx="282" cy="88" r="9" stroke-width="7.5"/>
</svg>
'@
$svgPair = @'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 296 256" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round">
  <path d="M122 26 H68 A40 40 0 0 0 28 66 V188 A44 44 0 0 0 72 232 H122 Z" stroke-width="11.5"/>
  <path d="M174 26 H228 A40 40 0 0 1 268 66 V188 A44 44 0 0 1 224 232 H174 Z" stroke-width="11.5"/>
  <path d="M36 25 C50 15 80 13 102 20 M260 25 C246 15 216 13 194 20" stroke-width="8.5"/>
  <circle cx="73" cy="88" r="19" stroke-width="9"/>
  <circle cx="75" cy="140" r="7.5" stroke-width="7.5"/><circle cx="75" cy="180" r="7.5" stroke-width="7.5"/><circle cx="55" cy="160" r="7.5" stroke-width="7.5"/><circle cx="95" cy="160" r="7.5" stroke-width="7.5"/>
  <circle cx="221" cy="70" r="7.5" stroke-width="7.5"/><circle cx="221" cy="110" r="7.5" stroke-width="7.5"/><circle cx="201" cy="90" r="7.5" stroke-width="7.5"/><circle cx="241" cy="90" r="7.5" stroke-width="7.5"/>
  <circle cx="223" cy="160" r="19" stroke-width="9"/>
</svg>
'@
$svgHorizR = @'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 384 144" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round">
  <path d="M290 128 C328 130 358 108 368 72" stroke-width="8"/>
  <path d="M18 16 H366 V68 A56 56 0 0 1 310 124 H74 A56 56 0 0 1 18 68 Z" stroke-width="10.5"/>
  <circle cx="106" cy="68" r="11" stroke-width="7.5"/>
  <circle cx="174" cy="68" r="23" stroke-width="8.5"/>
  <circle cx="272" cy="41" r="9.5" stroke-width="7.5"/><circle cx="272" cy="95" r="9.5" stroke-width="7.5"/><circle cx="245" cy="68" r="9.5" stroke-width="7.5"/><circle cx="299" cy="68" r="9.5" stroke-width="7.5"/>
  <path d="M323 38 H341 M332 29 V47" stroke-width="8"/>
</svg>
'@
$svgHorizL = @'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 384 144" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round">
  <path d="M94 128 C56 130 26 108 16 72" stroke-width="8"/>
  <path d="M18 16 H366 V68 A56 56 0 0 1 310 124 H74 A56 56 0 0 1 18 68 Z" stroke-width="10.5"/>
  <line x1="46" y1="38" x2="66" y2="38" stroke-width="8"/>
  <circle cx="114" cy="68" r="23" stroke-width="8.5"/>
  <circle cx="216" cy="41" r="9.5" stroke-width="7.5"/><circle cx="216" cy="95" r="9.5" stroke-width="7.5"/><circle cx="189" cy="68" r="9.5" stroke-width="7.5"/><circle cx="243" cy="68" r="9.5" stroke-width="7.5"/>
  <rect x="276" y="58" width="19" height="19" stroke-width="7.5"/>
</svg>
'@
$svgHandheld = @'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 576 256" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round">
  <path d="M102 26 H54 A40 40 0 0 0 14 66 V188 A44 44 0 0 0 58 232 H102 Z" stroke-width="11.5"/>
  <path d="M474 26 H522 A40 40 0 0 1 562 66 V188 A44 44 0 0 1 518 232 H474 Z" stroke-width="11.5"/>
  <path d="M22 25 C36 15 66 13 88 20 M554 25 C540 15 510 13 488 20" stroke-width="8.5"/>
  <rect x="102" y="26" width="372" height="206" stroke-width="11.5"/>
  <rect x="126" y="48" width="324" height="162" stroke-width="8.5"/>
  <line x1="116" y1="20" x2="146" y2="20" stroke-width="8"/>
  <circle cx="56" cy="88" r="18" stroke-width="9"/>
  <circle cx="58" cy="141" r="7.2" stroke-width="7.5"/><circle cx="58" cy="179" r="7.2" stroke-width="7.5"/><circle cx="39" cy="160" r="7.2" stroke-width="7.5"/><circle cx="77" cy="160" r="7.2" stroke-width="7.5"/>
  <circle cx="518" cy="71" r="7.2" stroke-width="7.5"/><circle cx="518" cy="109" r="7.2" stroke-width="7.5"/><circle cx="499" cy="90" r="7.2" stroke-width="7.5"/><circle cx="537" cy="90" r="7.2" stroke-width="7.5"/>
  <circle cx="520" cy="160" r="18" stroke-width="9"/>
</svg>
'@
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_pro.svg") $svgPro
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_joycon_pair.svg") $svgPair
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_joycon_horiz_right.svg") $svgHorizR
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_joycon_horiz_left.svg") $svgHorizL
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_handheld.svg") $svgHandheld

# ==============================================================================
# Optional hollow-outline visual preview contact sheet across all 3 themes
# ==============================================================================
if ($PreviewPath -ne "") {
    function Draw-TintedPng($G, [string]$FileName, [float]$X, [float]$Y, [float]$W, [float]$H, $Color) {
        $img = [System.Drawing.Image]::FromFile((Join-Path $OutPngDir $FileName))
        $cm = New-Object System.Drawing.Imaging.ColorMatrix
        $cm.Matrix00 = $Color.R / 255.0
        $cm.Matrix11 = $Color.G / 255.0
        $cm.Matrix22 = $Color.B / 255.0
        $cm.Matrix33 = $Color.A / 255.0
        $ia = New-Object System.Drawing.Imaging.ImageAttributes
        $ia.SetColorMatrix($cm)
        $dest = New-Object System.Drawing.Rectangle ([int][Math]::Round($X)), ([int][Math]::Round($Y)), ([int][Math]::Round($W)), ([int][Math]::Round($H))
        $G.DrawImage($img, $dest, 0, 0, $img.Width, $img.Height, [System.Drawing.GraphicsUnit]::Pixel, $ia)
        $ia.Dispose()
        $img.Dispose()
    }

    $pw = 1360; $ph = 860
    $pbmp = New-Object System.Drawing.Bitmap $pw, $ph
    $pg = [System.Drawing.Graphics]::FromImage($pbmp)
    $pg.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $pg.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic

    $themes = @(
        @{ Name = "Dark OLED (#0B0F17)"; Bg = [System.Drawing.Color]::FromArgb(255, 11, 15, 23); Neutral = [System.Drawing.Color]::FromArgb(255, 232, 240, 252); Yellow = [System.Drawing.Color]::FromArgb(255, 230, 255, 0); },
        @{ Name = "Light Grey (#D8DDE5)"; Bg = [System.Drawing.Color]::FromArgb(255, 216, 221, 229); Neutral = [System.Drawing.Color]::FromArgb(255, 26, 36, 54); Yellow = [System.Drawing.Color]::FromArgb(255, 121, 134, 0); },
        @{ Name = "30th Anniversary (#C9CAC4)"; Bg = [System.Drawing.Color]::FromArgb(255, 201, 202, 196); Neutral = [System.Drawing.Color]::FromArgb(255, 26, 36, 54); Yellow = [System.Drawing.Color]::FromArgb(255, 121, 134, 0); }
    )
    $neonBlue = [System.Drawing.Color]::FromArgb(255, 10, 185, 230)
    $neonRed  = [System.Drawing.Color]::FromArgb(255, 255, 60, 40)
    $font = New-Object System.Drawing.Font "Segoe UI", 13, ([System.Drawing.FontStyle]::Bold)
    $fontSm = New-Object System.Drawing.Font "Segoe UI", 11

    for ($ti = 0; $ti -lt 3; $ti++) {
        $t = $themes[$ti]
        $y0 = $ti * 286
        $br = New-Object System.Drawing.SolidBrush $t.Bg
        $tbr = New-Object System.Drawing.SolidBrush $t.Neutral
        $pg.FillRectangle($br, 0, $y0, $pw, 286)
        $pg.DrawString("$($t.Name)  —  Hollow Outlines | Top: 4x zoom (136px) | Bottom: 1x 720p actual (34px, +25%)", $font, $tbr, 24, ($y0 + 12))

        # 4x zoom row (136px tall, 82.5px horiz)
        $zy = $y0 + 48
        Draw-TintedPng $pg "pro_outline.png" 28 $zy 187 136 $t.Neutral

        Draw-TintedPng $pg "pair_left_outline.png" 244 $zy 157 136 $neonBlue
        Draw-TintedPng $pg "pair_right_outline.png" 244 $zy 157 136 $neonRed

        Draw-TintedPng $pg "horiz_left_outline.png" 432 ($zy + 27) 220 82.5 $neonBlue
        Draw-TintedPng $pg "horiz_right_outline.png" 680 ($zy + 27) 220 82.5 $t.Yellow

        Draw-TintedPng $pg "handheld_tablet_outline.png" 936 $zy 306 136 $t.Neutral
        Draw-TintedPng $pg "handheld_left_outline.png" 936 $zy 306 136 $neonBlue
        Draw-TintedPng $pg "handheld_right_outline.png" 936 $zy 306 136 $neonRed

        # 1x 720p actual scale row (exact +25% bottom-left footer simulation!)
        $ay = $y0 + 216
        $pg.DrawString("1x 720p:", $fontSm, $tbr, 24, ($ay + 7))
        Draw-TintedPng $pg "pro_outline.png" 98 $ay 46.75 34 $t.Neutral
        $pg.DrawString("1", $fontSm, $tbr, 152, ($ay + 7))

        Draw-TintedPng $pg "pair_left_outline.png" 190 $ay 39.3 34 $neonBlue
        Draw-TintedPng $pg "pair_right_outline.png" 190 $ay 39.3 34 $neonRed
        $pg.DrawString("2", $fontSm, $tbr, 237, ($ay + 7))

        Draw-TintedPng $pg "horiz_left_outline.png" 274 ($ay + 7) 55 20.6 $neonBlue
        $pg.DrawString("3", $fontSm, $tbr, 336, ($ay + 7))

        Draw-TintedPng $pg "horiz_right_outline.png" 374 ($ay + 7) 55 20.6 $t.Yellow
        $pg.DrawString("4", $fontSm, $tbr, 436, ($ay + 7))

        Draw-TintedPng $pg "handheld_tablet_outline.png" 476 $ay 76.5 34 $t.Neutral
        Draw-TintedPng $pg "handheld_left_outline.png" 476 $ay 76.5 34 $neonBlue
        Draw-TintedPng $pg "handheld_right_outline.png" 476 $ay 76.5 34 $neonRed
        $pg.DrawString("1", $fontSm, $tbr, 560, ($ay + 7))

        # Neutral monochrome handheld check
        Draw-TintedPng $pg "handheld_tablet_outline.png" 620 $ay 76.5 34 $t.Neutral
        Draw-TintedPng $pg "handheld_left_outline.png" 620 $ay 76.5 34 $t.Neutral
        Draw-TintedPng $pg "handheld_right_outline.png" 620 $ay 76.5 34 $t.Neutral
        $pg.DrawString("1 (OLED/Grey)", $fontSm, $tbr, 704, ($ay + 7))

        $br.Dispose(); $tbr.Dispose()
    }
    $font.Dispose(); $fontSm.Dispose()
    $pg.Dispose()
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $PreviewPath) | Out-Null
    $pbmp.Save($PreviewPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $pbmp.Dispose()
}

Write-Output "Generated 8 hollow outline PNGs + 5 reference SVGs."
Get-ChildItem $OutPngDir | Select-Object Name, Length
