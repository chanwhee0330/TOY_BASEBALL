# 팀 브랜딩 이미지에서 유니폼·로고 텍스처와 팀 선택 화면 글자 그림을 만든다.
#
# 실행 (PowerShell):  powershell -ExecutionPolicy Bypass -File Tools/make_uniform_textures.ps1
# 입력:  Assets/Branding/<팀이름>.png   (1376x768, 왼쪽 HOME 유니폼, 가운데 로고, 오른쪽 AWAY 유니폼 배치)
# 출력:  Assets/Textures/uniform_<팀이름>_home.png, uniform_<팀이름>_away.png  (1024x512 유니폼 아틀라스)
#        Assets/Textures/logo_<팀이름>.png
#        Assets/Textures/teams.txt   (게임이 읽는 팀 목록, 파일 이름 순서)
#        Assets/Textures/ui_help.png, ui_label_1p.png, ui_label_2p.png, ui_title.png
#
# 유니폼 아틀라스 (텍스처 좌표 u):
#   0.0 ~ 0.5  몸통 앞판. 브랜딩 이미지의 유니폼 몸통(소매 제외)을 잘라 늘린다.
#   0.5 ~ 1.0  무늬만 있는 천. 글자 없는 몸통 아래쪽 조각을 같은 배율로 이어 붙인다 (등판·팔에 쓴다).

Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent $PSScriptRoot
$branding = Join-Path $root "Assets\Branding"
$out = Join-Path $root "Assets\Textures"
New-Item -ItemType Directory -Force $out | Out-Null

# 브랜딩 이미지 안의 위치 (픽셀). HOME 은 왼쪽, AWAY 는 오른쪽 유니폼.
$front = @{ home = @(122, 230, 221, 370); away = @(1032, 230, 221, 370) }   # x, y, 폭, 높이
$patch = @{ home = @(125, 430, 90, 170); away = @(1035, 430, 80, 170) }    # 글자·단추 없는 천 조각
$logo = @(445, 95, 490, 580)

function New-Graphics($bitmap) {
  $g = [System.Drawing.Graphics]::FromImage($bitmap)
  $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
  $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
  $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
  $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
  return $g
}
function Rect($a) { New-Object System.Drawing.Rectangle $a[0], $a[1], $a[2], $a[3] }

# 로고 둘레의 흰 바탕을 투명하게 만든다. 가장자리에서 이어진 밝은 픽셀만 지우므로
# 로고 안쪽의 흰 부분(공, 글자 테두리)은 그대로 남는다. 경계는 밝기에 따라 반투명으로 부드럽게 한다.
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @"
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public static class LogoBackground {
  const int Light = 200;   // 이보다 밝으면 바탕으로 본다 (RGB 중 가장 어두운 값 기준)
  const int White = 245;   // 이보다 밝으면 완전히 투명
  public static void Clear(Bitmap bitmap) {
    int w = bitmap.Width, h = bitmap.Height;
    var data = bitmap.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadWrite, PixelFormat.Format32bppArgb);
    var px = new byte[data.Stride * h];
    Marshal.Copy(data.Scan0, px, 0, px.Length);
    Func<int, int, int> at = (x, y) => y * data.Stride + x * 4;
    Func<int, int> minc = i => Math.Min(px[i], Math.Min(px[i + 1], px[i + 2]));
    var seen = new bool[w * h];
    var queue = new Queue<int>();
    for (int x = 0; x < w; ++x) { queue.Enqueue(x); queue.Enqueue((h - 1) * w + x); }
    for (int y = 0; y < h; ++y) { queue.Enqueue(y * w); queue.Enqueue(y * w + w - 1); }
    while (queue.Count > 0) {
      int p = queue.Dequeue();
      if (seen[p]) continue;
      int x = p % w, y = p / w, i = at(x, y);
      int m = minc(i);
      if (m < Light) continue;
      seen[p] = true;
      px[i + 3] = (byte)(m >= White ? 0 : 255 * (White - m) / (White - Light));
      if (x > 0) queue.Enqueue(p - 1);
      if (x < w - 1) queue.Enqueue(p + 1);
      if (y > 0) queue.Enqueue(p - w);
      if (y < h - 1) queue.Enqueue(p + w);
    }
    Marshal.Copy(px, 0, data.Scan0, px.Length);
    bitmap.UnlockBits(data);
  }
}
"@

$teams = @()
foreach ($file in Get-ChildItem $branding -Filter *.png | Sort-Object Name) {
  $name = $file.BaseName
  $source = [System.Drawing.Bitmap]::FromFile($file.FullName)
  try {
    foreach ($kit in "home", "away") {
      $atlas = New-Object System.Drawing.Bitmap 1024, 512
      $g = New-Graphics $atlas
      try {
        # 앞판: 몸통을 512x512 에 맞춘다
        $g.DrawImage($source, (New-Object System.Drawing.Rectangle 0, 0, 512, 512), (Rect $front[$kit]), [System.Drawing.GraphicsUnit]::Pixel)
        # 천: 앞판과 같은 배율로 조각을 이어 붙여 무늬 간격을 맞춘다
        $scale = 512.0 / $front[$kit][2]
        $tileW = [int][math]::Ceiling($patch[$kit][2] * $scale)
        $tileH = [int][math]::Ceiling($patch[$kit][3] * $scale)
        $g.SetClip((New-Object System.Drawing.Rectangle 512, 0, 512, 512))
        for ($y = 0; $y -lt 512; $y += $tileH) {
          for ($x = 512; $x -lt 1024; $x += $tileW) {
            $g.DrawImage($source, (New-Object System.Drawing.Rectangle $x, $y, $tileW, $tileH), (Rect $patch[$kit]), [System.Drawing.GraphicsUnit]::Pixel)
          }
        }
      } finally { $g.Dispose() }
      $atlas.Save((Join-Path $out "uniform_${name}_$kit.png"), [System.Drawing.Imaging.ImageFormat]::Png)
      $atlas.Dispose()
    }
    $logoBitmap = $source.Clone((Rect $logo), [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    [LogoBackground]::Clear($logoBitmap)
    $logoBitmap.Save((Join-Path $out "logo_$name.png"), [System.Drawing.Imaging.ImageFormat]::Png)
    $logoBitmap.Dispose()
    $teams += $name
    "made textures for $name"
  } finally { $source.Dispose() }
}
[System.IO.File]::WriteAllLines((Join-Path $out "teams.txt"), [string[]]$teams)

# 팀 선택 화면 글자 그림 (배경까지 칠한 불투명 그림)
function Save-TextImage($path, $width, $height, $background, $text, $size, $bold) {
  $bitmap = New-Object System.Drawing.Bitmap $width, $height
  $g = New-Graphics $bitmap
  try {
    $g.Clear($background)
    $style = if ($bold) { [System.Drawing.FontStyle]::Bold } else { [System.Drawing.FontStyle]::Regular }
    $font = New-Object System.Drawing.Font "Malgun Gothic", $size, $style, ([System.Drawing.GraphicsUnit]::Pixel)
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = [System.Drawing.StringAlignment]::Center
    $format.LineAlignment = [System.Drawing.StringAlignment]::Center
    $g.DrawString($text, $font, [System.Drawing.Brushes]::White, (New-Object System.Drawing.RectangleF 0, 0, $width, $height), $format)
    $font.Dispose()
  } finally { $g.Dispose() }
  $bitmap.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $bitmap.Dispose()
}
$panel = [System.Drawing.Color]::FromArgb(255, 18, 24, 38)
Save-TextImage (Join-Path $out "ui_title.png") 900 110 $panel "팀 선택" 64 $true
Save-TextImage (Join-Path $out "ui_help.png") 1400 90 $panel "1P  A / D 로 팀 고르기        2P  ← / → 로 팀 고르기        Enter 경기 시작" 34 $false
Save-TextImage (Join-Path $out "ui_label_1p.png") 160 70 ([System.Drawing.Color]::FromArgb(255, 200, 56, 48)) "1P" 46 $true
Save-TextImage (Join-Path $out "ui_label_2p.png") 160 70 ([System.Drawing.Color]::FromArgb(255, 40, 90, 200)) "2P" 46 $true
"teams: $($teams -join ', ')"
