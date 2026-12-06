#
# Windows version of test_executive_mode.sh: tests for executive mode,
# "cpi FILE [ARGS...]", which compiles FILE and runs it, passing ARGS and
# standard input to the program (see "Executive mode" in README.md).
#
# Usage: powershell -ExecutionPolicy Bypass -File tests\test_executive_mode.ps1 [-Cpi path\to\cpi.exe] [-Skip "NAME..."]
#
# The last part runs the sample programs tests\NAME.cpp listed in $samples.
# A sample that the compiler does not support is skipped: the sample stops
# itself with '#error "... not supported"' (checking feature test macros
# such as __cpp_lib_print), or the compiler rejects its CompileOptions.
# -Skip leaves out samples by name, for a case that can't be caught so.
#
# cl.exe need not be on PATH: cpi.exe sets up the MSVC environment itself
# (vcvarsall.bat, found with vswhere).
#
# KNOWN checks are behaviour that is wrong today. They print XFAIL and do
# not fail the run; when one starts to pass it prints XPASS, so it can be
# turned into a normal check.
#
# Differences from the Linux version:
#  - On Windows the program reads piped stdin directly (not through the
#    pseudo console), so EOF, no echo and long lines work: normal checks.
#  - "\r\n" line endings are normal on Windows, so that check is left out.
#  - A Japanese argument is left out: the program gets argv in the ANSI
#    code page, so what it prints depends on the system locale.
#  - Extra KNOWN: the pseudo console's escape sequences end up in the output.
#
# Save this file as UTF-8 with BOM: Windows PowerShell 5.1 reads a file
# without BOM in the ANSI code page and breaks the Japanese strings.

param(
    [string]$Cpi = (Join-Path $PSScriptRoot '..\cpi.exe'),
    [string]$Skip = ''
)

$ErrorActionPreference = 'Stop'
$Cpi = (Resolve-Path $Cpi).Path
$script:failures = 0

function Check([string]$Name, [bool]$Ok, [string]$Details) {
    if ($Ok) {
        Write-Output "PASS: $Name"
    } else {
        Write-Output "FAIL: $Name"
        Write-Output "  $Details"
        $script:failures++
    }
}

function Known([string]$Name, [bool]$Ok) {
    if ($Ok) {
        Write-Output "XPASS: $Name (fixed? make it a normal check)"
    } else {
        Write-Output "XFAIL: $Name"
    }
}

# Quotes one argument for the command line (MSVC CRT rules).
function Quote-Arg([string]$a) {
    if ($a -eq '') { return '""' }
    if ($a -notmatch '[\s"]') { return $a }
    return '"' + ($a -replace '(\\*)"', '$1$1\"' -replace '(\\+)$', '$1$1') + '"'
}

# Runs cpi and returns .Raw (stdout + stderr as is), .Out (escape sequences
# and \r removed, trimmed) and .Code (exit code, or 'timeout').
# Stdin is written to cpi's standard input, which is then closed (EOF).
function Invoke-Cpi([string[]]$CpiArgs, [string]$Stdin = '', [string]$Dir = $work, [int]$TimeoutSec = 60) {
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $Cpi
    $psi.Arguments = ($CpiArgs | ForEach-Object { Quote-Arg $_ }) -join ' '
    $psi.WorkingDirectory = $Dir
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardInput = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.StandardOutputEncoding = [Text.Encoding]::UTF8
    $psi.StandardErrorEncoding = [Text.Encoding]::UTF8

    # The stdin writer must not write a UTF-8 BOM (EF BB BF) first: the
    # program would read it as input. On .NET Framework (Windows PowerShell
    # 5.1) the writer uses [Console]::InputEncoding, which has a BOM when
    # the console code page is 65001 (as on GitHub Actions); .NET Core has
    # StandardInputEncoding instead.
    $noBom = New-Object Text.UTF8Encoding $false
    $savedInputEncoding = $null
    if ($psi.PSObject.Properties['StandardInputEncoding']) {
        $psi.StandardInputEncoding = $noBom
    } else {
        try {
            $savedInputEncoding = [Console]::InputEncoding
            [Console]::InputEncoding = $noBom
        } catch {
            $savedInputEncoding = $null  # no console: no BOM either
        }
    }
    try {
        $p = [Diagnostics.Process]::Start($psi)
    } finally {
        if ($savedInputEncoding) {
            try { [Console]::InputEncoding = $savedInputEncoding } catch {}
        }
    }
    $outTask = $p.StandardOutput.ReadToEndAsync()
    $errTask = $p.StandardError.ReadToEndAsync()
    if ($Stdin) {
        $bytes = [Text.Encoding]::UTF8.GetBytes($Stdin)
        $p.StandardInput.BaseStream.Write($bytes, 0, $bytes.Length)
    }
    $p.StandardInput.Close()

    $timedOut = -not $p.WaitForExit($TimeoutSec * 1000)
    if ($timedOut) {
        taskkill.exe /T /F /PID $p.Id 2>&1 | Out-Null
        $p.WaitForExit()
    }
    $raw = $outTask.Result + $errTask.Result
    $clean = $raw -replace "\x1b\][^\x07]*\x07", '' -replace "\x1b\[[0-9;?]*[A-Za-z]", '' -replace "`r", ''
    [pscustomobject]@{
        Raw  = $raw
        Out  = $clean.Trim()
        Code = $(if ($timedOut) { 'timeout' } else { $p.ExitCode })
    }
}

$work = Join-Path ([IO.Path]::GetTempPath()) ('cpi-test-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $work | Out-Null

try {
    #########################################################################
    ## Arguments
    #########################################################################

    # args.cpp: prints its arguments, one per bracket.
    Set-Content -Encoding ASCII "$work\args.cpp" @'
#include <cstdio>
int main(int argc, char *argv[])
{
    printf("argc=%d", argc);
    for (int i = 1; i < argc; i++) printf(" [%s]", argv[i]);
    printf("\n");
}
'@

    $r = Invoke-Cpi @("$work\args.cpp")
    Check 'args: none' ($r.Out -ceq 'argc=1') "output: $($r.Out)"
    Check 'args: exit status 0' ($r.Code -eq 0) "status: $($r.Code)"

    $r = Invoke-Cpi @("$work\args.cpp", 'a', 'b c', '')
    Check 'args: spaces and empty arg' ($r.Out -ceq 'argc=4 [a] [b c] []') "output: $($r.Out)"

    $r = Invoke-Cpi @("$work\args.cpp", 'x*y', '$HOME', "it's", '%PATH%')
    Check 'args: special characters' ($r.Out -ceq "argc=5 [x*y] [`$HOME] [it's] [%PATH%]") "output: $($r.Out)"

    # Relative path to the file, run from the folder that holds it.
    $r = Invoke-Cpi @('args.cpp', 'rel') -Dir $work
    Check 'args: relative file path' ($r.Out -ceq 'argc=2 [rel]') "output: $($r.Out)"

    # Arguments after the file that start with "-" go to the program, not
    # to cpi (they used to be parsed as cpi's options: "Unknown option", or
    # --help showed cpi's help).
    $r = Invoke-Cpi @("$work\args.cpp", '-n', '5')
    Check "args: '-n 5' reaches the program" ($r.Out -ceq 'argc=3 [-n] [5]') "output: $($r.Out)"

    $r = Invoke-Cpi @("$work\args.cpp", '--help', '-v', '-')
    Check "args: '--help -v -' reach the program" ($r.Out -ceq 'argc=4 [--help] [-v] [-]') "output: $($r.Out)"

    # cpi's own -debug option (writes dummy.cpp) is not taken from the
    # program's arguments.
    $r = Invoke-Cpi @('args.cpp', '-debug') -Dir $work
    Check "args: '-debug' reaches the program" ($r.Out -ceq 'argc=2 [-debug]' -and -not (Test-Path "$work\dummy.cpp")) "output: $($r.Out)"

    # cpi's own options before the file still work.
    $r = Invoke-Cpi @('--version')
    Check "args: cpi's own option" ($r.Out -cmatch '^cpi \d') "output: $($r.Out)"


    #########################################################################
    ## Standard input
    #########################################################################

    # one.cpp: reads one line from stdin and prints it with the first argument.
    Set-Content -Encoding ASCII "$work\one.cpp" @'
#include <iostream>
#include <string>
int main(int argc, char *argv[])
{
    std::string s;
    std::getline(std::cin, s);
    std::cout << "arg=" << (argc > 1 ? argv[1] : "-") << " in=" << s
              << " len=" << s.size() << std::endl;
}
'@

    $r = Invoke-Cpi @("$work\one.cpp", 'X') "hello`n"
    Check 'stdin: one line' ($r.Out -ceq 'arg=X in=hello len=5') "output: $($r.Out)"

    $r = Invoke-Cpi @("$work\one.cpp", 'X') "こんにちは`n"
    Check 'stdin: UTF-8' ($r.Out -ceq 'arg=X in=こんにちは len=15') "output: $($r.Out)"

    # args.cpp (from "Arguments") does not read stdin.
    $r = Invoke-Cpi @("$work\args.cpp", 'q')
    Check 'stdin: empty, not read' ($r.Out -ceq 'argc=2 [q]' -and $r.Code -eq 0) "output: $($r.Out), status: $($r.Code)"

    $r = Invoke-Cpi @("$work\one.cpp", 'F') "first`r`nsecond`r`n"
    Check 'stdin: CRLF input' ($r.Out -ceq 'arg=F in=first len=5') "output: $($r.Out)"

    $r = Invoke-Cpi @("$work\one.cpp", 'E') "secret`n"
    Check 'stdin: input is not echoed to the output' ($r.Out -ceq 'arg=E in=secret len=6') "output: $($r.Out)"

    $long = 'x' * 5000
    $r = Invoke-Cpi @("$work\one.cpp", 'L') "$long`n"
    Check 'stdin: 5000-character line is not cut' ($r.Out -match 'len=5000$') "output: $($r.Out.Substring(0, [Math]::Min(80, $r.Out.Length)))..."


    #########################################################################
    ## EOF on standard input
    #########################################################################

    # lines.cpp: reads stdin until EOF.
    Set-Content -Encoding ASCII "$work\lines.cpp" @'
#include <iostream>
#include <string>
int main()
{
    std::string s;
    int n = 0;
    while (std::getline(std::cin, s)) {
        std::cout << "line" << ++n << "=" << s << "\n";
    }
    std::cout << "total=" << n << std::endl;
}
'@

    $r = Invoke-Cpi @("$work\lines.cpp") "first`nsecond`n"
    Check 'stdin: EOF reaches the program' ($r.Out -ceq "line1=first`nline2=second`ntotal=2") "output: $($r.Out), status: $($r.Code)"

    $r = Invoke-Cpi @("$work\lines.cpp") "first`nsecond"
    Check 'stdin: EOF after a line without newline' ($r.Out -ceq "line1=first`nline2=second`ntotal=2") "output: $($r.Out), status: $($r.Code)"

    $r = Invoke-Cpi @("$work\lines.cpp")
    Check 'stdin: EOF on empty input' ($r.Out -ceq 'total=0' -and $r.Code -eq 0) "output: $($r.Out), status: $($r.Code)"


    #########################################################################
    ## Output
    #########################################################################

    # When stdout is not a console the program runs without the pseudo
    # console, whose escape sequences (cursor, window title) used to be
    # written after the program's output. Uses args.cpp from above.
    $r = Invoke-Cpi @("$work\args.cpp")
    Check 'output: no escape sequences' (-not $r.Raw.Contains([char]0x1b)) "output: $($r.Raw -replace "\x1b", '<ESC>')"


    #########################################################################
    ## Exit status
    #########################################################################

    # status.cpp: exits with the status given as the first argument.
    Set-Content -Encoding ASCII "$work\status.cpp" @'
#include <cstdlib>
int main(int argc, char *argv[]) { return argc > 1 ? std::atoi(argv[1]) : 0; }
'@

    # The program's exit status is passed on (cpi used to exit with 0).
    $r = Invoke-Cpi @("$work\status.cpp", '3')
    Check 'exit status of the program is returned' ($r.Code -eq 3) "status: $($r.Code)"


    #########################################################################
    ## Sample programs: tests\NAME.cpp ARGS... must exit with status 0
    #########################################################################

    # The reason if the output of a failed run says the compiler does not
    # support the sample: an '#error "... not supported"' of the sample, or
    # the compiler rejecting an option (clang-cl). Otherwise $null.
    function Get-UnsupportedReason([string]$Out) {
        if ($Out -match '([^"\n]*not supported|unknown argument[^;\n]*)') {
            return $matches[1].Trim()
        }
        $null
    }

    # NAME and the arguments passed to the program
    $samples = @(
        'helloworld'
        'sqrt 7'
        'fibonacci 10'
        'fibonacci_coroutine 50'
        'unique_ptr'
        'optional'
        'expect 98765'
        'if_initializer'
        'ranges'
        'concept_add'
        'dgemm'
        'u8hello'
        'stacktrace'
        'import_std'
        'zip'
        'switch_statement'
        'meta'
        'cpp23_language'
        'cpp23_ranges'
        'cpp23_utility'
        'cpp23_generator'
        'cpp23_flat_map'
        'cpp23_mdspan'
        'cpp26_language'
        'cpp26_newest'
    )
    $skipNames = $Skip -split '\s+' | Where-Object { $_ }
    $top = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

    foreach ($sample in $samples) {
        $name, $sampleArgs = $sample -split ' '
        if ($skipNames -contains $name) {
            Write-Output "SKIP: sample: $name (-Skip)"
            continue
        }
        # Run in the top folder, as from the command line (import_std looks
        # for the std module there)
        $r = Invoke-Cpi (@("tests\$name.cpp") + @($sampleArgs | Where-Object { $_ })) -Dir $top -TimeoutSec 300
        if ($r.Code -ne 0) {
            $reason = Get-UnsupportedReason $r.Out
            if ($reason) {
                Write-Output "SKIP: sample: $name ($reason)"
                continue
            }
        }
        # The output of cpi (the program's, or the compile errors), then the
        # result
        if ($r.Out) {
            $r.Out -split "`n" | ForEach-Object { "    $_" }
        }
        Check "sample: $sample" ($r.Code -eq 0) "status: $($r.Code)"
    }
}
finally {
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}

Write-Output ''
if ($script:failures -eq 0) {
    Write-Output 'All executive mode tests passed.'
    exit 0
} else {
    Write-Output "$($script:failures) executive mode test(s) failed."
    exit 1
}
