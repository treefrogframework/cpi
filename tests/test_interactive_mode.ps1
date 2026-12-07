#
# Windows version of test_interactive_mode.sh: tests for interactive mode,
# pasting multiple lines (commits e90460e and 252c070) and C++23 code.
#
# Usage: powershell -ExecutionPolicy Bypass -File tests\test_interactive_mode.ps1 [-Cpi path\to\cpi.exe] [-WaitSec 5]
#
# On Windows cpi reads keys from the console (ReadConsoleInputW), not from
# a pipe. So a small helper, ConsoleDriver.exe, is compiled first: it runs
# cpi on a hidden console of its own and types each chunk into that console
# as key events, all at once, which is how a paste arrives. It waits WaitSec
# seconds after each chunk so cpi can compile and run, and types ".quit" at
# the end.
#
# cl.exe need not be on PATH: cpi.exe sets up the MSVC environment itself
# (vcvarsall.bat, found with vswhere).
#
# Differences from the Linux version:
#  - No CRLF case: a pasted "\r\n" is one Enter key on the console, so it is
#    the same as the "\n" case.
#  - No EOF cases: console input has no EOF.
#  - The C++23 cases look for the value anywhere in the output, not for a
#    whole line: the console output may have escape sequences on the line.
#
# Save this file as UTF-8 with BOM, like test_executive_mode.ps1.

param(
    [string]$Cpi = (Join-Path $PSScriptRoot '..\cpi.exe'),
    [int]$WaitSec = 5
)

$ErrorActionPreference = 'Stop'
$Cpi = (Resolve-Path $Cpi).Path
$script:failures = 0

function Expect-Contains([string]$Name, [string]$Out, [string]$Text) {
    Write-Output "TEST $Name"
    if ($Out.Contains($Text)) {
        Write-Output 'PASS'
    } else {
        Write-Output 'FAIL'
        Write-Output "  expected to find: $Text"
        Write-Output '---- output ----'; Write-Output $Out; Write-Output '----------------'
        $script:failures++
    }
}

function Expect-NotContains([string]$Name, [string]$Out, [string]$Text) {
    Write-Output "TEST $Name"
    if ($Out.Contains($Text)) {
        Write-Output 'FAIL'
        Write-Output "  did not expect: $Text"
        Write-Output '---- output ----'; Write-Output $Out; Write-Output '----------------'
        $script:failures++
    } else {
        Write-Output 'PASS'
    }
}

# ConsoleDriver.exe WAIT_MS TIMEOUT_MS CPI_EXE BASE64_CHUNK...
# Exit code: cpi's exit code, 124 on timeout.
$driverSource = @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public static class ConsoleDriver
{
    [StructLayout(LayoutKind.Explicit, CharSet = CharSet.Unicode)]
    struct INPUT_RECORD {
        [FieldOffset(0)]  public ushort EventType;
        [FieldOffset(4)]  public int    bKeyDown;
        [FieldOffset(8)]  public ushort wRepeatCount;
        [FieldOffset(10)] public ushort wVirtualKeyCode;
        [FieldOffset(12)] public ushort wVirtualScanCode;
        [FieldOffset(14)] public char   UnicodeChar;
        [FieldOffset(16)] public uint   dwControlKeyState;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct SECURITY_ATTRIBUTES { public int nLength; public IntPtr lpSecurityDescriptor; public int bInheritHandle; }

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct STARTUPINFO {
        public int cb; public string lpReserved; public string lpDesktop; public string lpTitle;
        public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
        public short wShowWindow, cbReserved2; public IntPtr lpReserved2;
        public IntPtr hStdInput, hStdOutput, hStdError;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct PROCESS_INFORMATION { public IntPtr hProcess, hThread; public int dwProcessId, dwThreadId; }

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr CreateFileW(string name, uint access, uint share, ref SECURITY_ATTRIBUTES sa, uint disposition, uint flags, IntPtr template);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr GetStdHandle(int n);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool SetHandleInformation(IntPtr h, uint mask, uint flags);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool CreateProcessW(string app, StringBuilder cmd, IntPtr pa, IntPtr ta, bool inherit, uint flags, IntPtr env, string dir, ref STARTUPINFO si, out PROCESS_INFORMATION pi);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool WriteConsoleInputW(IntPtr h, INPUT_RECORD[] records, uint count, out uint written);
    [DllImport("kernel32.dll")]
    static extern uint WaitForSingleObject(IntPtr h, uint ms);
    [DllImport("kernel32.dll")]
    static extern bool GetExitCodeProcess(IntPtr h, out uint code);

    // Types s on the console: one key-down event per character; "\n",
    // "\r" and "\r\n" become one Enter key.
    static void Type(IntPtr hIn, string s)
    {
        var list = new List<INPUT_RECORD>();
        for (int i = 0; i < s.Length; i++) {
            char c = s[i];
            if (c == '\r' && i + 1 < s.Length && s[i + 1] == '\n') continue;
            var r = new INPUT_RECORD { EventType = 1, bKeyDown = 1, wRepeatCount = 1 };
            if (c == '\r' || c == '\n') { r.wVirtualKeyCode = 0x0D; r.UnicodeChar = '\r'; }
            else { r.UnicodeChar = c; }
            list.Add(r);
        }
        uint written;
        if (!WriteConsoleInputW(hIn, list.ToArray(), (uint)list.Count, out written))
            throw new Exception("WriteConsoleInputW failed: " + Marshal.GetLastWin32Error());
    }

    public static int Main(string[] args)
    {
        int waitMs = int.Parse(args[0]);
        uint timeoutMs = uint.Parse(args[1]);
        string exe = args[2];

        var sa = new SECURITY_ATTRIBUTES { nLength = Marshal.SizeOf(typeof(SECURITY_ATTRIBUTES)), bInheritHandle = 1 };
        IntPtr hIn = CreateFileW("CONIN$", 0xC0000000, 3, ref sa, 3, 0, IntPtr.Zero);  // read/write, share read/write, OPEN_EXISTING
        if (hIn == new IntPtr(-1)) {
            Console.Error.WriteLine("ConsoleDriver: no console (start it with CreateNoWindow)");
            return 2;
        }
        IntPtr hOut = GetStdHandle(-11), hErr = GetStdHandle(-12);
        SetHandleInformation(hOut, 1, 1);  // HANDLE_FLAG_INHERIT
        SetHandleInformation(hErr, 1, 1);

        var si = new STARTUPINFO { cb = Marshal.SizeOf(typeof(STARTUPINFO)), dwFlags = 0x100 };  // STARTF_USESTDHANDLES
        si.hStdInput = hIn; si.hStdOutput = hOut; si.hStdError = hErr;
        PROCESS_INFORMATION pi;
        if (!CreateProcessW(null, new StringBuilder("\"" + exe + "\""), IntPtr.Zero, IntPtr.Zero, true, 0, IntPtr.Zero, null, ref si, out pi)) {
            Console.Error.WriteLine("ConsoleDriver: CreateProcess failed: " + Marshal.GetLastWin32Error());
            return 2;
        }

        Thread.Sleep(waitMs);
        for (int i = 3; i < args.Length; i++) {
            Type(hIn, Encoding.UTF8.GetString(Convert.FromBase64String(args[i])));
            Thread.Sleep(waitMs);
        }
        Type(hIn, ".quit\n");

        if (WaitForSingleObject(pi.hProcess, timeoutMs) != 0) {
            Process.Start(new ProcessStartInfo("taskkill.exe", "/T /F /PID " + pi.dwProcessId) { UseShellExecute = false, CreateNoWindow = true }).WaitForExit();
            return 124;
        }
        uint code;
        GetExitCodeProcess(pi.hProcess, out code);
        return (int)code;
    }
}
'@

# Runs cpi in interactive mode, typing each chunk, and returns its output
# with \r removed.
function Invoke-Repl([string[]]$Chunks) {
    $b64 = $Chunks | ForEach-Object { [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($_)) }
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $driver
    $psi.Arguments = "$($WaitSec * 1000) 120000 `"$Cpi`" $($b64 -join ' ')"
    $psi.WorkingDirectory = $work
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true          # gives the driver a hidden console
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $p = [Diagnostics.Process]::Start($psi)
    $outTask = $p.StandardOutput.ReadToEndAsync()
    $errTask = $p.StandardError.ReadToEndAsync()
    $p.WaitForExit()
    $out = ($outTask.Result + $errTask.Result) -replace "`r", ''
    if ($p.ExitCode -ne 0) { $out += "`n(exit code $($p.ExitCode))" }
    $out
}

# Text @'...'@  returns the lines of a here-string with "\n" line endings
# (whatever the file's are) and a newline after the last line.
function Text([string]$s) {
    ($s -replace "`r", '') + "`n"
}

# Supports MACRO: the compiler (with cpi's settings) defines the feature
# test macro MACRO, so a check that needs it can run.
function Supports([string]$Macro) {
    $f = Join-Path $work 'feature.cpp'
    Set-Content -Encoding ASCII $f "#include <version>`n#if !defined($Macro)`n#error unsupported`n#endif`nint main() {}"
    $ErrorActionPreference = 'Continue'  # stderr of a native command must not stop the script
    & $Cpi $f *> $null
    $LASTEXITCODE -eq 0
}

$show = ".show`n"

$work = Join-Path ([IO.Path]::GetTempPath()) ('cpi-test-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $work | Out-Null
$driver = Join-Path $work 'ConsoleDriver.exe'
Add-Type -TypeDefinition $driverSource -OutputAssembly $driver -OutputType ConsoleApplication

try {
    #########################################################################
    # 1. Pasted lines are split: headers go to the header section and each
    #    statement becomes its own line. Blank lines are dropped.
    #########################################################################
    $paste = Text @'
#include <cstdio>
int x = 20;

int y = 22;
printf("sum=%d\n", x + y);
'@
    $out = Invoke-Repl @($paste, $show)
    Expect-Contains    'paste: program runs'          $out 'sum=42'
    Expect-Contains    'paste: header stored'         $out '  1| #include <cstdio>'
    Expect-Contains    'paste: 1st statement stored'  $out '  2| int x = 20;'
    Expect-Contains    'paste: 2nd statement stored'  $out '  3| int y = 22;'
    Expect-Contains    'paste: 3rd statement stored'  $out '  4| printf("sum=%d\n", x + y);'
    Expect-NotContains 'paste: blank line not stored' $out '  5|'


    #########################################################################
    # 2. A single line typed with a compile error is removed again
    #    (fixed in 252c070).
    #########################################################################
    $out = Invoke-Repl @("#include <cstdio>`n",
                         "int ok = 1;`n",
                         "int bad = ;`n",
                         $show)
    Expect-Contains    'single error line: good line kept' $out '  2| int ok = 1;'
    Expect-NotContains 'single error line: removed'        $out '  3| int bad = ;'


    #########################################################################
    # 3. Lines pasted together are all kept even if they fail to compile,
    #    so the user can fix them with .del instead of pasting again (e90460e).
    #########################################################################
    $paste = Text @'
#include <cstdio>
int p = 1;
int q = ;
'@
    $out = Invoke-Repl @($paste, $show)
    Expect-Contains    'pasted error: 1st line kept'  $out '  2| int p = 1;'
    Expect-Contains    'pasted error: bad line kept'  $out '  3| int q = ;'


    #########################################################################
    # 4. C++23 in interactive mode: the value of the last expression is
    #    printed and the output of std::println is shown. Skipped if the
    #    compiler does not support the feature.
    #########################################################################
    if (Supports '__cpp_explicit_this_parameter') {
        $out = Invoke-Repl @("auto fib = [](this auto self, int n) -> int { return n < 2 ? n : self(n - 1) + self(n - 2); };`n",
                             "fib(20);`n")
        Expect-Contains 'c++23: deducing this (recursive lambda)' $out '6765'
    } else {
        Write-Output 'SKIP c++23: deducing this (recursive lambda)'
    }

    if (Supports '__cpp_lib_ranges_fold') {
        $paste = Text @'
#include <algorithm>
#include <functional>
#include <vector>
'@
        $out = Invoke-Repl @($paste,
                             "std::vector<int> v {100, 20, 3};`n",
                             "std::ranges::fold_left(v, 0, std::plus {});`n")
        Expect-Contains 'c++23: ranges::fold_left value' $out '123'
    } else {
        Write-Output 'SKIP c++23: ranges::fold_left value'
    }

    if (Supports '__cpp_lib_print') {
        $out = Invoke-Repl @("#include <print>`n",
                             "std::println(`"hello {}`", 23);`n")
        Expect-Contains 'c++23: std::println' $out 'hello 23'
    } else {
        Write-Output 'SKIP c++23: std::println'
    }
}
finally {
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}

Write-Output ''
if ($script:failures -eq 0) {
    Write-Output 'All interactive mode tests passed.'
    exit 0
} else {
    Write-Output "$($script:failures) interactive mode test(s) failed."
    exit 1
}
