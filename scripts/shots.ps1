try { Set-DisplayResolution -Width 1600 -Height 1000 -Force -ErrorAction Stop } catch { Write-Output "resolution: $_" }
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
Add-Type -TypeDefinition @"
using System; using System.Runtime.InteropServices; using System.Text;
public class W {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(int f, int x, int y, int d, int e);
  [DllImport("user32.dll")] public static extern void keybd_event(byte k, byte s, int f, int e);
  [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int hh, bool r);
  public struct RECT { public int L, T, R, B; }
  public struct POINT { public int X, Y; }
  public static IntPtr Find(string part) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => { var sb = new StringBuilder(512); GetWindowText(h, sb, 512);
      if (IsWindowVisible(h) && sb.ToString().Contains(part)) { found = h; return false; } return true; }, IntPtr.Zero);
    return found;
  }
  public static string Titles() {
    var all = new StringBuilder();
    EnumWindows((h, l) => { var sb = new StringBuilder(512); GetWindowText(h, sb, 512);
      if (IsWindowVisible(h) && sb.Length > 0) all.Append(sb.ToString()).Append(" | "); return true; }, IntPtr.Zero);
    return all.ToString();
  }
}
"@
function Shot($name, $h) {
  $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $x = 0; $y = 0; $w = $b.Width; $hh = $b.Height
  if ($h -and $h -ne [IntPtr]::Zero) { $r = New-Object W+RECT; [void][W]::GetWindowRect($h, [ref]$r); $x = [Math]::Max(0,$r.L); $y = [Math]::Max(0,$r.T); $w = [Math]::Min($b.Width,$r.R) - $x; $hh = [Math]::Min($b.Height,$r.B) - $y }
  $bmp = New-Object System.Drawing.Bitmap $w, $hh
  $g = [System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($x, $y, 0, 0, $bmp.Size)
  $ms = New-Object IO.MemoryStream; $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
  $s = [Convert]::ToBase64String($ms.ToArray())
  Write-Output "SHOT-BEGIN $name"
  for ($i = 0; $i -lt $s.Length; $i += 8000) { Write-Output ("SHOT " + $s.Substring($i, [Math]::Min(8000, $s.Length - $i))) }
  Write-Output "SHOT-END $name"
}
function ClickClient($h, $cx, $cy) {
  $p = New-Object W+POINT; $p.X = $cx; $p.Y = $cy; [void][W]::ClientToScreen($h, [ref]$p)
  [void][W]::SetCursorPos($p.X, $p.Y); Start-Sleep -Milliseconds 150
  [W]::mouse_event(2, 0, 0, 0, 0); Start-Sleep -Milliseconds 60; [W]::mouse_event(4, 0, 0, 0, 0)
}

function ClickAbs($x, $y, $b = 2) { [void][W]::SetCursorPos($x, $y); Start-Sleep -Milliseconds 250; [W]::mouse_event($b,0,0,0,0); Start-Sleep -Milliseconds 60; [W]::mouse_event($b*2,0,0,0,0); Start-Sleep -Milliseconds 400 }
function Wheel($d) { [W]::mouse_event(0x800, 0, 0, $d, 0); Start-Sleep -Milliseconds 700 }
function Key($k, $ms = 500) { [System.Windows.Forms.SendKeys]::SendWait($k); Start-Sleep -Milliseconds $ms }
function Files($p) { Get-ChildItem $p -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object { "FILE $($_.FullName) $($_.Length)" } }
function Search($t) { Key "{ESC}" 300; Key "{ESC}" 300; Key "^l" 300; Key "^a" 200; Key $t 1500; Key "{ESC}" 300; Key "{ENTER}" 9000; Key "{ESC}" 500 }


New-Item -ItemType Directory -Force run | Out-Null
$zip = (Get-ChildItem dl -Recurse -Filter *.zip | Select-Object -First 1).FullName
if ($zip) { 7z x $zip -orun -y | Out-Null } else { Copy-Item dl/* run -Recurse -Force }
if (-not (Test-Path run/Grabber.exe)) { $e = Get-ChildItem dl -Recurse -Filter Grabber.exe | Select-Object -First 1; Copy-Item "$($e.DirectoryName)/*" run -Recurse -Force }
choco install ffmpeg -y --no-progress | Select-Object -Last 3
New-Item -ItemType Directory -Force "C:/my tools/ffmpeg/bin" | Out-Null
Get-ChildItem C:\ProgramData\chocolatey\lib\ffmpeg* -Recurse -Include ffmpeg.exe, ffprobe.exe | ForEach-Object { Copy-Item $_.FullName "C:/my tools/ffmpeg/bin" }
$env:PATH = ($env:PATH -split ";" | Where-Object { -not (Test-Path (Join-Path $_ "ffmpeg.exe") -ErrorAction SilentlyContinue) }) -join ";"
Write-Output "in PATH: $((Get-Command ffmpeg -ErrorAction SilentlyContinue).Source)"
$cat = "C:/69test/$([char]0x732B) folder"
New-Item -ItemType Directory -Force $cat, "C:/69conv/$([char]0x732B) in" | Out-Null
& "C:/my tools/ffmpeg/bin/ffmpeg.exe" -v error -f lavfi -i "testsrc2=s=640x360:r=24:d=4" -c:v libvpx-vp9 "C:/69conv/$([char]0x732B) in/a.webm"
& "C:/my tools/ffmpeg/bin/ffmpeg.exe" -v error -f lavfi -i "testsrc2=s=320x240:r=12:d=2" "C:/69conv/b.gif"
Files "C:/69conv"
Set-Content -Encoding utf8NoBOM run/settings.ini "[General]`r`ntheme=69 AMOLED`r`naccent=#00ff00`r`nfirstload=false`r`ncrashed=false`r`nsites=safebooru.org`r`nlimit=30`r`nsend_usage_data=false`r`nconfirm_close=false`r`ncheck_for_updates=-1`r`nssl_autocorrect=always`r`n[Save]`r`npath=$cat`r`npath_real=$cat`r`nfilename=%md5%.%ext%`r`nfilename_real=%md5%.%ext%`r`nMp4\enabled=true`r`nffmpegPath=C:/my tools/ffmpeg/bin/ffmpeg.exe`r`n[Coloring]`r`nColors\generals=#000000`r`n"
Set-Content run/tabs.json '{"version":2,"current":0,"tabs":[{"type":"tag","tags":["animated_gif","no_humans"],"page":1,"perpage":30,"columns":1,"sites":["safebooru.org"],"postFiltering":[],"mergeResults":false,"isLocked":false,"lastUrls":{}},{"type":"tag","tags":["video","no_humans","rating:general"],"page":1,"perpage":30,"columns":1,"sites":["gelbooru.com"],"postFiltering":[],"mergeResults":false,"isLocked":false,"lastUrls":{}},{"type":"tag","tags":["translated","comic","rating:general","order:comment_count"],"page":1,"perpage":20,"columns":1,"sites":["danbooru.donmai.us"],"postFiltering":[],"mergeResults":false,"isLocked":false,"lastUrls":{}}]}'
$p = Start-Process -FilePath run/Grabber.exe -WorkingDirectory run -PassThru
Start-Sleep -Seconds 25
$main = [W]::Find("Grabber")
[void][W]::MoveWindow($main, 0, 0, 1024, 728, $true); Start-Sleep -Seconds 2
[void][W]::SetForegroundWindow($main); Start-Sleep -Milliseconds 500
Shot "a-main" $null
Key "{HOME}"; Key "s" 9000; Shot "b-converting" $null; Start-Sleep -Seconds 40; Shot "c-converted" $null; Files "C:/69test"
Get-ChildItem "C:/69test" -Recurse -Include *.mp4 | ForEach-Object { "MP4 $($_.FullName) $($_.Length): " + ((& "C:/my tools/ffmpeg/bin/ffprobe.exe" -v error -show_entries "stream=codec_name,width,height:stream_disposition=attached_pic" -of csv=p=0 $_.FullName) -join " / ") }
Key "{HOME}" 500; Key "{ENTER}" 16000; Shot "d-play" $null; Key "{ESC}" 900
Key "%4" 1500; Shot "e-downloads" $null; Key "%1" 1000
Write-Output "=== options"
Key "^p" 4000; $opt = [W]::Find("Options"); [void][W]::MoveWindow($opt, 10, 5, 1000, 720, $true); Start-Sleep -Seconds 1
Key "b" 200; Key "a" 1000; Key "{TAB}" 300; Key " " 2500; Shot "f-backup" $null
Key "{ESC}" 900; Key "{ESC}" 900
Write-Output "=== close and start again"
$main = [W]::Find("Grabber"); [void][W]::SetForegroundWindow($main); Key "{F9}" 1000; Shot "g-nolog" $null
[void]$p.CloseMainWindow(); Start-Sleep -Seconds 6; Write-Output "closed: $($p.HasExited) $($p.ExitCode) | $([W]::Titles())"
$p = Start-Process -FilePath run/Grabber.exe -WorkingDirectory run -PassThru; Start-Sleep -Seconds 20
$main = [W]::Find("Grabber"); [void][W]::SetForegroundWindow($main); Start-Sleep -Seconds 1; Shot "h-again" $null
Get-ChildItem run/logs, run/main.log -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object { "LOG $($_.FullName)"; Get-Content $_.FullName | Select-String "Error|Warning|Video|multimedia|ffmpeg|audio" | Select-Object -Last 70 | ForEach-Object { $l = $_.ToString(); $l.Substring(0, [Math]::Min(300, $l.Length)) } }
Get-CimInstance Win32_SoundDevice | ForEach-Object { "SOUND $($_.Name)" }
Get-CimInstance Win32_VideoController | ForEach-Object { "GPU $($_.Name)" }
Get-ChildItem $env:TEMP -Recurse -Include *.mp4,*.webm -ErrorAction SilentlyContinue | ForEach-Object { "$($_.FullName) $($_.Length): " + (& "C:/my tools/ffmpeg/bin/ffprobe.exe" -v error -show_entries stream=codec_name,pix_fmt,width,height -of csv=p=0 $_.FullName) }
Get-Process Grabber -ErrorAction SilentlyContinue | Stop-Process -Force
exit 0
