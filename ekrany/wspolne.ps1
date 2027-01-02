# Wspólne: obraz okna i położenie elementów prawdziwego programu, w 14 językach.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing, System.Windows.Forms, UIAutomationClient, UIAutomationTypes
Add-Type 'using System; using System.Text; using System.Runtime.InteropServices; public static class W {
 [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rr,B; }
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y);
 [DllImport("user32.dll")] public static extern void mouse_event(uint f,uint x,uint y,uint d,UIntPtr e);
 [DllImport("user32.dll")] public static extern void keybd_event(byte k,byte s,uint f,UIntPtr e);
 [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out R r);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c,string t);
 [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr h,int a,out R r,int s);
 public static R Rect(IntPtr h){ R r; if(DwmGetWindowAttribute(h,9,out r,16)!=0) GetWindowRect(h,out r); return r; }
 public static void Key(byte k){ keybd_event(k,0,0,UIntPtr.Zero); System.Threading.Thread.Sleep(50); keybd_event(k,0,2,UIntPtr.Zero); }
 public static void Click(int x,int y){ SetCursorPos(x,y); System.Threading.Thread.Sleep(120); mouse_event(2,0,0,0,UIntPtr.Zero); mouse_event(4,0,0,0,UIntPtr.Zero); }
 public static void RClick(int x,int y){ SetCursorPos(x,y); System.Threading.Thread.Sleep(200); mouse_event(8,0,0,0,UIntPtr.Zero); System.Threading.Thread.Sleep(60); mouse_event(16,0,0,0,UIntPtr.Zero); } }'
[void][W]::SetProcessDPIAware()
$A = [System.Windows.Automation.AutomationElement]; $T = [System.Windows.Automation.TreeScope]
$idx = @{}; $langs = 'pl','en','de','fr','es','it','pt','nl','cs','sk','uk','ru','tr','zh'
function Items($p) { @($A::RootElement.FindAll($T::Descendants, (New-Object System.Windows.Automation.PropertyCondition $A::ProcessIdProperty, $p.Id))) }
function Region($x, $y, $w, $h, $f) { $m = New-Object System.Drawing.Bitmap $w, $h; $g = [System.Drawing.Graphics]::FromImage($m); $g.CopyFromScreen($x, $y, 0, 0, $m.Size); $m.Save($f); $g.Dispose(); $m.Dispose() }
function Shot($p, $dir, $n) {
  [W]::SetCursorPos(1, 1) | Out-Null; Start-Sleep -Milliseconds 500
  $h = [W]::GetForegroundWindow(); $r = [W]::Rect($h); $w = $r.Rr - $r.L; $hh = $r.B - $r.T; Region $r.L $r.T $w $hh "$dir\$n.png"
  $e = Items $p | ForEach-Object { $c = $_.Current; $b = $c.BoundingRectangle; if ($b.IsEmpty) { ,@($c.Name, $c.ControlType.ProgrammaticName, 0, 0, 0, 0) } else { ,@($c.Name, $c.ControlType.ProgrammaticName, [int]($b.X - $r.L), [int]($b.Y - $r.T), [int]$b.Width, [int]$b.Height) } }
  ConvertTo-Json @{ w = $w; h = $hh; e = @($e) } -Depth 5 -Compress | Set-Content "$dir\$n.json" -Encoding utf8
}
function Press($p, $lang, $key, $name) {
  $all = Items $p
  if ($lang -eq 'pl') { $f = -1; for ($i = 0; $i -lt $all.Count; $i++) { if ($all[$i].Current.Name -eq $name -and $all[$i].Current.ControlType.ProgrammaticName -notmatch 'Window|TitleBar') { $f = $i } }
    if ($f -lt 0) { $all | ForEach-Object { Write-Host "UIA: $($_.Current.ControlType.ProgrammaticName) | $($_.Current.Name)" }; throw "Brak elementu: $name" }; $idx[$key] = $f }
  $b = $all[$idx[$key]].Current.BoundingRectangle; [W]::Click([int]($b.X + $b.Width / 2), [int]($b.Y + $b.Height / 2)); Start-Sleep -Milliseconds 1200
}
function Run1($exe, $arg) {
  $p = if ($arg) { Start-Process $exe -ArgumentList $arg -PassThru } else { Start-Process $exe -PassThru }
  for ($i = 0; $i -lt 40; $i++) { Start-Sleep -Milliseconds 500; $p.Refresh(); if ($p.MainWindowHandle -ne 0) { break } }
  Start-Sleep 3; $p.Refresh(); [void][W]::SetForegroundWindow($p.MainWindowHandle); Start-Sleep -Milliseconds 700
  $r = [W]::Rect($p.MainWindowHandle); [W]::Click($r.L + 200, $r.T + 12); Start-Sleep -Milliseconds 300; $p
}
function Stop1($p) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; Start-Sleep -Milliseconds 700 }
function Safe($n, $b) { try { & $b } catch { Write-Host "::error::$n $_"; $script:zle = 1 } }
