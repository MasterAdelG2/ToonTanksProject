# Second half of Tools\build_brand.ps1: puts the rendered pictures and the logo together, in every size that is needed.
param([string]$Project, [string]$Engine)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition (Get-Content "$PSScriptRoot\Brand.cs" -Raw) -ReferencedAssemblies System.Drawing

$made = "$Project\Intermediate\ToonContent\Brand"
$textures = "$made\Textures"
New-Item -ItemType Directory -Force $textures | Out-Null

function New-Picture([int]$Width, [int]$Height, [scriptblock]$Draw) {
	$picture = New-Object System.Drawing.Bitmap $Width, $Height
	$g = [Brand]::Fine($picture)
	& $Draw $g
	$g.Dispose()
	$picture
}
function Save-Picture($Picture, [string]$File, [switch]$Solid) {
	New-Item -ItemType Directory -Force (Split-Path $File) | Out-Null
	$format = if ($File.EndsWith('.bmp')) { [System.Drawing.Imaging.ImageFormat]::Bmp } else { [System.Drawing.Imaging.ImageFormat]::Png }
	if ($Solid) {
		# Without transparency, for places that do not know it
		$flat = $Picture.Clone([System.Drawing.Rectangle]::FromLTRB(0, 0, $Picture.Width, $Picture.Height), [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
		$flat.Save($File, $format); $flat.Dispose()
	}
	else { $Picture.Save($File, $format) }
}

# ---- Logo and scene ----

$logo = [Brand]::Logo("$Engine\Engine\Content\Slate\Fonts\Roboto-Black.ttf", 1400)
Save-Picture $logo "$textures\T_Logo.png"
Save-Picture ([Brand]::Wheel(128)) "$textures\T_Wheel.png"

$raw = [System.Drawing.Image]::FromFile("$made\title.png")
if ($raw.Width * 9 -ne $raw.Height * 16) { throw "The scene has a wrong shape: $($raw.Width) x $($raw.Height)" }
$scene = [Brand]::Resize($raw, 1920, 1080); $raw.Dispose()
Save-Picture $scene "$textures\T_Title.png" -Solid

# The logo stays clear of the edges that a longer phone screen cuts off.
function Add-Title([int]$Width, [int]$Height, [double]$LogoShare, [double]$Top) {
	New-Picture $Width $Height {
		param($g)
		[Brand]::Cover($g, $scene, (New-Object System.Drawing.Rectangle 0, 0, $Width, $Height), 0.5)
		$w = $Width * $LogoShare; $h = $w * $logo.Height / $logo.Width
		$g.DrawImage($logo, [single](($Width - $w) / 2), [single]($Height * $Top), [single]$w, [single]$h)
	}
}
$title = Add-Title 1920 1080 0.44 0.07
Save-Picture $title "$Project\Marketing\ToonTanks_title_1920x1080.png" -Solid
Save-Picture (Add-Title 1024 500 0.44 0.03) "$Project\Marketing\ToonTanks_feature_1024x500.png" -Solid
Save-Picture $logo "$Project\Marketing\ToonTanks_logo.png"

# Start screens on a PC: the game (only a Splash.bmp gets into a packaged one), and the editor, which writes its progress on the
# lowest 60 lines
Save-Picture ([Brand]::Resize($title, 960, 540)) "$Project\Content\Splash\Splash.bmp" -Solid
$editor = [Brand]::Resize($title, 960, 540)
$g = [Brand]::Fine($editor)
$strip = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(205, 22, 26, 46))
$g.FillRectangle($strip, 0, 474, 960, 66); $g.Dispose()
Save-Picture $editor "$Project\Content\Splash\EdSplash.png" -Solid

# Start screen on phones: scene and logo are two layers, so the logo is never cut off. See splashscreen_l.xml
$android = "$Project\Build\Android\res"
Save-Picture ([Brand]::Resize($title, 960, 540)) "$android\drawable\splashscreen_landscape.png" -Solid
New-Item -ItemType Directory -Force "$android\drawable-nodpi" | Out-Null
[Brand]::SaveJpeg($scene, "$android\drawable-nodpi\toon_splash_scene.jpg", 92)
Save-Picture ([Brand]::Resize($logo, 1000, 520)) "$android\drawable-nodpi\toon_splash_logo.png"

# ---- Icon ----

$tank = [Brand]::CutOut("$made\icon_black.png", "$made\icon_white.png")
$box = [Brand]::Bounds($tank)
$icon = New-Picture 1024 1024 {
	param($g)
	$all = New-Object System.Drawing.Rectangle 0, 0, 1024, 1024
	$g.SetClip([Brand]::Rounded((New-Object System.Drawing.RectangleF 14, 14, 996, 996), 178)) # its edge ends under the frame
	[Brand]::Burst($g, $all, 512, 600, [System.Drawing.Color]::FromArgb(255, 176, 32), [System.Drawing.Color]::FromArgb(255, 202, 48), [System.Drawing.Color]::FromArgb(225, 255, 246, 190))
	$w = 940.0; $h = $w * $box.Height / $box.Width
	if ($h -gt 800) { $h = 800.0; $w = $h * $box.Width / $box.Height }
	$x = (1024 - $w) / 2; $y = 960 - $h
	$shade = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(70, 92, 42, 0))
	$g.FillEllipse($shade, [single]($x + $w * 0.02), [single](960 - 118), [single]($w * 0.96), [single]150)
	$g.DrawImage($tank, (New-Object System.Drawing.Rectangle ([int]$x), ([int]$y), ([int]$w), ([int]$h)), $box, [System.Drawing.GraphicsUnit]::Pixel)
	# A dark frame holds it together on any background
	$g.ResetClip()
	$edge = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(22, 26, 46)), 34
	$g.DrawPath($edge, [Brand]::Rounded((New-Object System.Drawing.RectangleF 17, 17, 990, 990), 176))
}
Save-Picture $icon "$Project\Marketing\ToonTanks_icon_1024.png"
Save-Picture ([Brand]::Resize($icon, 512, 512)) "$Project\Marketing\ToonTanks_icon_512.png"
[Brand]::SaveIco($icon, "$Project\Build\Windows\Application.ico")
Save-Picture ([Brand]::Resize($icon, 192, 192)) "$Project\ToonTanks.png" # the picture in the project list of the launcher
# Android 8 and later cut icons into the phone's own shape, so background and tank are separate there. See drawable-anydpi-v26
$back = New-Picture 432 432 {
	param($g)
	[Brand]::Burst($g, (New-Object System.Drawing.Rectangle 0, 0, 432, 432), 216, 240, [System.Drawing.Color]::FromArgb(255, 176, 32), [System.Drawing.Color]::FromArgb(255, 202, 48), [System.Drawing.Color]::FromArgb(225, 255, 246, 190))
}
Save-Picture $back "$android\drawable-nodpi\toon_icon_background.png" -Solid
$front = New-Picture 432 432 {
	param($g)
	$w = 234.0; $h = $w * $box.Height / $box.Width # only a circle of 264 in the middle is sure to be seen
	$x = (432 - $w) / 2; $y = 216 - $h * 0.53
	$shade = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(70, 92, 42, 0))
	$g.FillEllipse($shade, [single]($x + $w * 0.02), [single]($y + $h - 30), [single]($w * 0.96), [single]40)
	$g.DrawImage($tank, (New-Object System.Drawing.Rectangle ([int]$x), ([int]$y), ([int]$w), ([int]$h)), $box, [System.Drawing.GraphicsUnit]::Pixel)
}
Save-Picture $front "$android\drawable-nodpi\toon_icon_tank.png"
foreach ($size in @{ 'drawable' = 192; 'drawable-ldpi' = 36; 'drawable-mdpi' = 48; 'drawable-hdpi' = 72; 'drawable-xhdpi' = 96; 'drawable-xxhdpi' = 144; 'drawable-xxxhdpi' = 192 }.GetEnumerator()) {
	Save-Picture ([Brand]::Resize($icon, $size.Value, $size.Value)) "$android\$($size.Key)\icon.png"
}
"Logo, title image, icon and start screens are ready. The big versions are in $Project\Marketing"
