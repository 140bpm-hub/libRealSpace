# hdart_upscale.ps1 - makes HD cockpit pictures with a local AI upscaler.
#
# 1. Start the game once with [Video] hd_art_dump = true and look around in the
#    cockpit (front, zoomed, left, right, rear, MFDs). The pictures are written
#    to <Game>\assets\hdtex\dump\.
# 2. Run this script: it downloads Real-ESRGAN (ncnn/Vulkan, runs on the GPU)
#    once into -Tools and upscales every dumped picture into
#    <Game>\assets\hdtex\cockpit\ with the same file name.
# 3. Start the game again (hd_art = true, default): the HD pictures are used.
#
# The pictures come from the game data (rights: EA). Keep them on this PC,
# never put them in a repository or share them.
#
# 3D cockpit: start once with hd_textures_dump = 1, then run with -Mode 3d
# (assets\hdtex\dump3d -> assets\hdtex) and set hd_textures = 1.
param(
    [string]$Game = "C:\dev\sc-run",
    [ValidateSet("2d", "3d")]
    [string]$Mode = "2d",
    [string]$Tools = "C:\dev\tools",
    # realesrgan-x4plus-anime suits drawn art, realesrgan-x4plus is the photo model
    [string]$Model = "realesrgan-x4plus-anime",
    [switch]$Force
)
$ErrorActionPreference = "Stop"

if ($Mode -eq "3d") {
    $dump = Join-Path $Game "assets\hdtex\dump3d"
    $pack = Join-Path $Game "assets\hdtex"
} else {
    $dump = Join-Path $Game "assets\hdtex\dump"
    $pack = Join-Path $Game "assets\hdtex\cockpit"
}
if (-not (Test-Path $dump)) {
    throw "No dumped pictures in $dump. Start the game with hd_art_dump = true (2d) or hd_textures_dump = 1 (3d) first."
}
New-Item -ItemType Directory -Force -Path $pack | Out-Null

$esrganDir = Join-Path $Tools "realesrgan-ncnn-vulkan"
$exe = Join-Path $esrganDir "realesrgan-ncnn-vulkan.exe"
if (-not (Test-Path $exe)) {
    New-Item -ItemType Directory -Force -Path $esrganDir | Out-Null
    $zip = Join-Path $Tools "realesrgan-ncnn-vulkan.zip"
    $url = "https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-windows.zip"
    Write-Host "Downloading Real-ESRGAN from $url"
    Invoke-WebRequest -Uri $url -OutFile $zip
    Expand-Archive -Path $zip -DestinationPath $esrganDir -Force
    $found = Get-ChildItem -Path $esrganDir -Recurse -Filter "realesrgan-ncnn-vulkan.exe" | Select-Object -First 1
    if ($null -eq $found) { throw "realesrgan-ncnn-vulkan.exe not found after download" }
    $exe = $found.FullName
}
$exeDir = Split-Path $exe

$files = Get-ChildItem -Path $dump -Filter "*.png"
$done = 0
foreach ($f in $files) {
    $out = Join-Path $pack $f.Name
    if ((Test-Path $out) -and -not $Force) { continue }
    # 4x; the game scales the result to its own HD factor.
    & $exe -i $f.FullName -o $out -n $Model -s 4 -f png -m (Join-Path $exeDir "models") | Out-Null
    if (Test-Path $out) { $done++ ; Write-Host "  $($f.Name)" } else { Write-Warning "failed: $($f.Name)" }
}
Write-Host "$done picture(s) upscaled into $pack"
