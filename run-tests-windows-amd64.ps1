if ($PSVersionTable.PSVersion.Major -lt 7) {
    $pwshCommand = Get-Command pwsh -ErrorAction SilentlyContinue
    if (-not $pwshCommand) {
        Write-Error "PowerShell 7 (pwsh) is required to run the parallel test runner."
        exit 1
    }
    & $pwshCommand.Source -NoProfile -File $PSCommandPath
    exit $LASTEXITCODE
}

$repoRoot = (Resolve-Path -LiteralPath $PSScriptRoot).Path
$testsRoot = Join-Path $repoRoot 'tests'

$gateScript = Join-Path $repoRoot 'check-test-stdlib.ps1'
$pwshExe = [System.Environment]::ProcessPath
if ([string]::IsNullOrEmpty($pwshExe)) {
    $pwshExe = (Get-Command pwsh).Source
}
$gateOutput = & $pwshExe -NoProfile -File $gateScript 2>&1
$gateExit = $LASTEXITCODE
$gateOutput | ForEach-Object { Write-Output $_ }
if ($gateExit -ne 0) {
    Write-Output "POLICY FAILURE: test source policy check failed; skipping all suites."
    exit 1
}

$suiteNames = @()
if (Test-Path -LiteralPath $testsRoot -PathType Container) {
    $suiteNames = @(
        Get-ChildItem -LiteralPath $testsRoot -Directory |
            ForEach-Object { $_.Name }
    )
}
if ($suiteNames.Count -gt 1) {
    [Array]::Sort($suiteNames, [System.StringComparer]::Ordinal)
}

$cap = [Environment]::ProcessorCount
if ($cap -lt 1) {
    $cap = 1
}

$compileResults = [System.Collections.Generic.List[object]]::new()
$runningBuilds = [System.Collections.Concurrent.ConcurrentDictionary[int, object]]::new()
$compileCompleted = $false

$cancelGuardSource = @'
using System;
using System.Collections.Concurrent;
using System.Diagnostics;

public static class CompileCancelGuard
{
    private static ConcurrentDictionary<int, object> runningBuilds;
    private static ConsoleCancelEventHandler handler;

    public static void Install(ConcurrentDictionary<int, object> builds)
    {
        runningBuilds = builds;
        handler = new ConsoleCancelEventHandler(OnCancel);
        Console.CancelKeyPress += handler;
    }

    public static void Uninstall()
    {
        if (handler != null)
        {
            Console.CancelKeyPress -= handler;
            handler = null;
        }
        runningBuilds = null;
    }

    private static void OnCancel(object sender, ConsoleCancelEventArgs e)
    {
        var builds = runningBuilds;
        if (builds == null)
        {
            return;
        }
        foreach (var entry in builds)
        {
            try
            {
                var process = entry.Value as Process;
                if (process != null && !process.HasExited)
                {
                    process.Kill(true);
                }
            }
            catch
            {
            }
        }
    }
}
'@
if (-not ('CompileCancelGuard' -as [type])) {
    Add-Type -TypeDefinition $cancelGuardSource -Language CSharp
}
[CompileCancelGuard]::Install($runningBuilds)

try {
    $suiteNames | ForEach-Object -Parallel {
        $suite = $_
        $root = $using:repoRoot
        $label = "tests/$suite"
        $suiteDir = Join-Path (Join-Path $root 'tests') $suite
        $buildScript = Join-Path $suiteDir 'build-windows-amd64.bat'

        if (-not (Test-Path -LiteralPath $buildScript -PathType Leaf)) {
            "Skipping $label - no build-windows-amd64.bat"
            [pscustomobject]@{
                Kind = 'result'
                Label = $label
                Outcome = 'skipped'
                Stage = $null
                Runner = $null
            }
            return
        }

        "Compiling tests in $label"

        $entered = $false
        $runner = $null
        $outcome = 'failed'
        $stage = 'build'

        try {
            Push-Location -LiteralPath $suiteDir -ErrorAction Stop
            $entered = $true
            Remove-Item -LiteralPath '.\test.exe' -Force -ErrorAction SilentlyContinue

            $psi = [System.Diagnostics.ProcessStartInfo]::new()
            $psi.FileName = 'cmd.exe'
            $psi.Arguments = '/c build-windows-amd64.bat'
            $psi.WorkingDirectory = $suiteDir
            $psi.UseShellExecute = $true
            $process = [System.Diagnostics.Process]::Start($psi)
            $tracker = $using:runningBuilds
            $null = $tracker.TryAdd($process.Id, $process)
            $process.WaitForExit()
            $buildExit = $process.ExitCode
            $process.Dispose()
            $removed = $null
            $null = $tracker.TryRemove($process.Id, [ref]$removed)

            if ($buildExit -eq 0) {
                if (Test-Path -LiteralPath '.\test.bat' -PathType Leaf) {
                    $runner = 'test.bat'
                    $outcome = 'built'
                    $stage = $null
                } elseif (Test-Path -LiteralPath '.\test.exe' -PathType Leaf) {
                    $runner = 'test.exe'
                    $outcome = 'built'
                    $stage = $null
                } else {
                    "Skipping $label - build produced no test binary"
                    $outcome = 'skipped'
                    $stage = $null
                }
            } else {
                "FAILED (build) $label"
            }
        } catch {
            if (-not $entered) {
                "FAILED (build) $label - cannot enter the suite directory"
            } else {
                "FAILED (build) $label"
            }
            $outcome = 'failed'
            $stage = 'build'
        } finally {
            if ($entered) {
                Pop-Location
            }
        }

        [pscustomobject]@{
            Kind = 'result'
            Label = $label
            Outcome = $outcome
            Stage = $stage
            Runner = $runner
        }
    } -ThrottleLimit $cap | ForEach-Object {
        if ($_ -is [string]) {
            Write-Output $_
        } elseif ($_.Kind -eq 'result') {
            $compileResults.Add($_)
        } else {
            Write-Output $_
        }
    }
    $compileCompleted = $true
} finally {
    [CompileCancelGuard]::Uninstall()
    if (-not $compileCompleted) {
        foreach ($entry in $runningBuilds.GetEnumerator()) {
            try {
                $child = $entry.Value
                if (-not $child.HasExited) {
                    $child.Kill($true)
                }
            } catch {
            }
        }
    }
}

$passed = 0
$failedCount = 0
$skipped = 0
$failedEntries = [System.Collections.Generic.List[string]]::new()

$byLabel = @{}
foreach ($result in $compileResults) {
    $byLabel[$result.Label] = $result
}
$labels = [string[]]@($compileResults | ForEach-Object { $_.Label })
if ($labels.Count -gt 1) {
    [Array]::Sort($labels, [System.StringComparer]::Ordinal)
}

foreach ($label in $labels) {
    $result = $byLabel[$label]
    switch ($result.Outcome) {
        'skipped' {
            $skipped++
        }
        'failed' {
            $failedCount++
            $failedEntries.Add("$($result.Label)[$($result.Stage)]")
        }
        'built' {
            $suiteName = $label.Substring('tests/'.Length)
            $suiteDir = Join-Path $testsRoot $suiteName
            $runner = $result.Runner
            $exitCode = 1
            Push-Location -LiteralPath $suiteDir
            try {
                $psi = [System.Diagnostics.ProcessStartInfo]::new()
                if ($runner -eq 'test.bat') {
                    $psi.FileName = 'cmd.exe'
                    $psi.Arguments = '/c test.bat'
                } else {
                    $psi.FileName = Join-Path $suiteDir $runner
                    $psi.Arguments = ''
                }
                $psi.WorkingDirectory = $suiteDir
                $psi.UseShellExecute = $false
                $process = [System.Diagnostics.Process]::Start($psi)
                $process.WaitForExit()
                $exitCode = $process.ExitCode
                $process.Dispose()
            } finally {
                Pop-Location
            }
            if ($exitCode -ne 0) {
                Write-Output "FAILED (test) $label"
                $failedCount++
                $failedEntries.Add("$($result.Label)[test]")
            } else {
                $passed++
            }
        }
    }
}

Write-Output ""
Write-Output "=== Test suite summary ==="
if ($failedCount -gt 0) {
    Write-Output "Failed suites:"
    $sortedFailed = [string[]]$failedEntries.ToArray()
    if ($sortedFailed.Count -gt 1) {
        [Array]::Sort($sortedFailed, [System.StringComparer]::Ordinal)
    }
    foreach ($entry in $sortedFailed) {
        Write-Output "  - $entry"
    }
    Write-Output "passed=$passed failed=$failedCount skipped=$skipped"
    exit 1
}
if ($passed -eq 0) {
    Write-Output "No test suite was run - check the tests directory"
    exit 1
}
Write-Output "passed=$passed failed=0 skipped=$skipped"
Write-Output "All tests completed successfully"
exit 0
