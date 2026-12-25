# Runs in the 10240 guest, in the user's interactive session (vmrun runProgramInGuest -activeWindow -interactive): one
# step of the DirectComposition workload a D0 tape records (docs/dcomp-plan.md, D0 item 3). tape10_session.ps1
# -Workload dcomp runs the steps one by one and takes a screenshot after each.
# Steps: windows (append every window, top-level, child and message-only, of every desktop this user may read, to
# windows.txt: hwnd pid process class title), probe (dcompprobe's scene, at rest), probe-commits (dcompprobe --commits),
# start-open/start-close (Win, Esc), actioncenter-open/-close (Win+A, Esc), taskview-open/-close (Win+Tab, Esc),
# alttab-hold/alttab-release (Alt down + Tab, then Alt up: the switcher stays up between the two), settings-open
# (ms-settings:), settings-page (ms-settings:personalization), settings-close (WM_CLOSE to Settings' frame), idle (2 s).
param([Parameter(Mandatory)][string]$Step, [string]$Log = 'C:\opendwm\tapes\workload.log',
      [string]$Windows = 'C:\opendwm\tapes\windows.txt')
$ErrorActionPreference = 'Continue'
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class K {
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  public static void Down(byte vk) { keybd_event(vk, 0, 0, UIntPtr.Zero); }
  public static void Up(byte vk) { keybd_event(vk, 0, 2, UIntPtr.Zero); }
  public static void Press(byte vk) { Down(vk); Up(vk); }
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc f, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr parent, EnumProc f, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string title);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  // WM_CLOSE to the top-level windows of a class whose title contains text (Settings' ApplicationFrameWindow).
  public static int Close(string cls, string text) {
    int n = 0;
    for (IntPtr h = FindWindowEx(IntPtr.Zero, IntPtr.Zero, cls, null); h != IntPtr.Zero; h = FindWindowEx(IntPtr.Zero, h, cls, null)) {
      var t = new StringBuilder(256); GetWindowText(h, t, 256);
      if (t.ToString().Contains(text)) { PostMessage(h, 0x10, IntPtr.Zero, IntPtr.Zero); n++; }
    }
    return n;
  }
  public static StringBuilder Dump() {
    var sb = new StringBuilder();
    EnumProc one = null;
    one = (h, l) => {
      uint pid; GetWindowThreadProcessId(h, out pid);
      var c = new StringBuilder(256); GetClassName(h, c, 256);
      var t = new StringBuilder(256); GetWindowText(h, t, 256);
      string name = "?";
      try { name = System.Diagnostics.Process.GetProcessById((int)pid).ProcessName; } catch {}
      sb.AppendFormat("{0} {1} {2} {3} {4}\r\n", h.ToInt64(), pid, name, c.ToString().Replace(' ', '_'), t);
      return true;
    };
    EnumWindows((h, l) => { one(h, l); EnumChildWindows(h, one, IntPtr.Zero); return true; }, IntPtr.Zero);
    // Message-only windows (HWND_MESSAGE = -3), which EnumWindows leaves out.
    for (IntPtr h = FindWindowEx(new IntPtr(-3), IntPtr.Zero, null, null); h != IntPtr.Zero; h = FindWindowEx(new IntPtr(-3), h, null, null))
      one(h, IntPtr.Zero);
    // The window station's other desktops, as far as this user may read them (not Winlogon's).
    EnumDesktops(GetProcessWindowStation(), (name, l) => {
      IntPtr d = OpenDesktop(name, 0, false, 0x41);   // DESKTOP_READOBJECTS | DESKTOP_ENUMERATE
      if (d != IntPtr.Zero) {
        sb.AppendFormat("# desktop {0}\r\n", name);
        EnumDesktopWindows(d, (h, l2) => { one(h, l2); EnumChildWindows(h, one, IntPtr.Zero); return true; }, IntPtr.Zero);
        CloseDesktop(d);
      } else sb.AppendFormat("# desktop {0}: not readable\r\n", name);
      return true;
    }, IntPtr.Zero);
    // Every live window whose HWND has a uniqueness word up to 0xFF (an HWND is index | uniqueness << 16; a guest
    // started recently has small ones): windows no enumeration above reaches, as two DComp targets of the D0 tapes.
    // About 0.2 s. Lines in the same form, title "-".
    var names = new System.Collections.Generic.Dictionary<uint, string>();
    sb.Append("# scan\r\n");
    for (int u = 1; u <= 0xFF; u++)
      for (int i = 1; i <= 0xFFFF; i++) {
        uint pid;
        IntPtr h = new IntPtr((u << 16) | i);
        if (GetWindowThreadProcessId(h, out pid) == 0) continue;
        string name;
        if (!names.TryGetValue(pid, out name)) {
          name = "?";
          try { name = System.Diagnostics.Process.GetProcessById((int)pid).ProcessName; } catch {}
          names[pid] = name;
        }
        var c = new StringBuilder(256); GetClassName(h, c, 256);
        sb.AppendFormat("{0} {1} {2} {3} -\r\n", h.ToInt64(), pid, name, c.ToString().Replace(' ', '_'));
      }
    return sb;
  }
  public delegate bool EnumDesktopProc([MarshalAs(UnmanagedType.LPWStr)] string name, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr GetProcessWindowStation();
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern bool EnumDesktops(IntPtr winsta, EnumDesktopProc f, IntPtr l);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr OpenDesktop(string name, uint flags, bool inherit, uint access);
  [DllImport("user32.dll")] public static extern bool EnumDesktopWindows(IntPtr desktop, EnumProc f, IntPtr l);
  [DllImport("user32.dll")] public static extern bool CloseDesktop(IntPtr desktop);
}
'@
function L($s) { Add-Content -Path $Log -Value ("{0:HH:mm:ss.fff} {1}" -f (Get-Date), $s) }
$VK_LWIN = 0x5B; $VK_ESC = 0x1B; $VK_TAB = 0x09; $VK_MENU = 0x12; $VK_A = 0x41
L "step $Step"
switch ($Step) {
  'windows'           { Add-Content -Path $Windows -Value ([K]::Dump().ToString()) }
  'start-open'        { [K]::Press($VK_LWIN); Start-Sleep 3 }
  'start-close'       { [K]::Press($VK_ESC); Start-Sleep 2 }
  'actioncenter-open' { [K]::Down($VK_LWIN); [K]::Press($VK_A); [K]::Up($VK_LWIN); Start-Sleep 3 }
  'actioncenter-close'{ [K]::Press($VK_ESC); Start-Sleep 2 }
  'taskview-open'     { [K]::Down($VK_LWIN); [K]::Press($VK_TAB); [K]::Up($VK_LWIN); Start-Sleep 3 }
  'taskview-close'    { [K]::Press($VK_ESC); Start-Sleep 2 }
  'alttab-hold'       { [K]::Down($VK_MENU); [K]::Press($VK_TAB); Start-Sleep 2 }
  'alttab-release'    { [K]::Up($VK_MENU); Start-Sleep 2 }
  'settings-open'     { Start-Process 'ms-settings:'; Start-Sleep 6 }
  'settings-page'     { Start-Process 'ms-settings:personalization'; Start-Sleep 4 }
  'settings-close'    { L ("WM_CLOSE to {0} Settings frame(s)" -f [K]::Close('ApplicationFrameWindow', 'Settings')); Start-Sleep 3 }
  'idle'              { Start-Sleep 2 }
  # dcompprobe (tools/win10/dcompprobe): the scene, at rest when the step ends (the screenshot); it closes itself.
  'probe'             { Start-Process C:\opendwm\tape10\dcompprobe.exe -ArgumentList '--seconds', '6', '--log', 'C:\opendwm\tapes\probe.log'; Start-Sleep 3 }
  # 10,000 commits (D1's exit test), at most 90 s: a blocked client is ended and logged.
  'probe-commits'     {
    $p = Start-Process -PassThru C:\opendwm\tape10\dcompprobe.exe -ArgumentList '--seconds', '1', '--commits', '10000', '--log', 'C:\opendwm\tapes\probe.log'
    if (-not $p.WaitForExit(90000)) { $p.Kill(); L 'dcompprobe --commits did not finish in 90 s: ended' }
  }
  default             { L "unknown step $Step"; exit 2 }
}
L "step $Step done"
