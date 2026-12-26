if ($PSVersionTable.PSVersion.Major -lt 7) {
    $pwshCommand = Get-Command pwsh -ErrorAction SilentlyContinue
    if (-not $pwshCommand) {
        Write-Error "PowerShell 7 (pwsh) is required to run the parallel demo runner."
        exit 1
    }
    & $pwshCommand.Source -NoProfile -File $PSCommandPath
    exit $LASTEXITCODE
}

$repoRoot = (Resolve-Path -LiteralPath $PSScriptRoot).Path
$demosRoot = Join-Path $repoRoot 'demos'

# Hard-coded run allowlist: the seven self-contained demos that build AND run
# to exit 0 with no arguments, fixtures, input, network, or model. Binary names
# are demo.exe except pem-inspect and bignumber-calc, which produce their own
# named binaries (handled by the generic demo.exe -> <demo>.exe preference).
$runAllowlist = @(
    'console',
    'logging',
    'ini-config',
    'gltf-parser',
    'pem-inspect',
    'trace',
    'bignumber-calc'
)

# Skip reasons for every demo that is built but NOT run.
$skipReasons = @{
    'network-server' = 'blocking server'
    'object-pool' = 'blocking server'
    'shutdown' = 'waits for Ctrl+C'
    'batch-renamer' = 'needs command-line arguments'
    'log-analyzer' = 'needs command-line arguments'
    'gzip-decompress' = 'needs command-line arguments'
    'untar' = 'needs command-line arguments'
    'github-fetch' = 'needs network'
    'gguf-probe' = 'needs model file'
    'meta-probe' = 'needs model file'
    'gpt-demo' = 'needs model file'
}

$demoNames = @()
if (Test-Path -LiteralPath $demosRoot -PathType Container) {
    $demoNames = @(
        Get-ChildItem -LiteralPath $demosRoot -Directory |
            ForEach-Object { $_.Name }
    )
}
if ($demoNames.Count -gt 1) {
    [Array]::Sort($demoNames, [System.StringComparer]::Ordinal)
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
    $demoNames | ForEach-Object -Parallel {
        $demo = $_
        $root = $using:repoRoot
        $label = "demos/$demo"
        $demoDir = Join-Path (Join-Path $root 'demos') $demo
        $buildScript = Join-Path $demoDir 'build-windows-amd64.bat'

        if (-not (Test-Path -LiteralPath $buildScript -PathType Leaf)) {
            "Skipping $label - no build-windows-amd64.bat"
            [pscustomobject]@{
                Kind = 'result'
                Label = $label
                Outcome = 'skipped'
                Stage = $null
            }
            return
        }

        "Compiling demo $label"

        $entered = $false
        $outcome = 'failed'
        $stage = 'build'

        try {
            Push-Location -LiteralPath $demoDir -ErrorAction Stop
            $entered = $true
            # Delete the stale binary candidates inside this demo's directory.
            Remove-Item -LiteralPath '.\demo.exe' -Force -ErrorAction SilentlyContinue
            Remove-Item -LiteralPath ".\$demo.exe" -Force -ErrorAction SilentlyContinue

            $psi = [System.Diagnostics.ProcessStartInfo]::new()
            $psi.FileName = 'cmd.exe'
            $psi.Arguments = '/c build-windows-amd64.bat'
            $psi.WorkingDirectory = $demoDir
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
                $outcome = 'built'
                $stage = $null
            } else {
                "FAILED (build) $label"
            }
        } catch {
            if (-not $entered) {
                "FAILED (build) $label - cannot enter the demo directory"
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
            $demoName = $label.Substring('demos/'.Length)
            if ($runAllowlist -notcontains $demoName) {
                $reason = $skipReasons[$demoName]
                if (-not $reason) {
                    $reason = 'not in the run allowlist'
                }
                Write-Output "Skipping $label - $reason"
                $skipped++
                continue
            }
            $demoDir = Join-Path $demosRoot $demoName
            $binary = $null
            foreach ($candidate in @('demo.exe', "$demoName.exe")) {
                if (Test-Path -LiteralPath (Join-Path $demoDir $candidate) -PathType Leaf) {
                    $binary = $candidate
                    break
                }
            }
            if (-not $binary) {
                Write-Output "FAILED (run) $label"
                $failedCount++
                $failedEntries.Add("$($result.Label)[run]")
                continue
            }
            $exitCode = 1
            Push-Location -LiteralPath $demoDir
            try {
                $psi = [System.Diagnostics.ProcessStartInfo]::new()
                $psi.FileName = Join-Path $demoDir $binary
                $psi.Arguments = ''
                $psi.WorkingDirectory = $demoDir
                $psi.UseShellExecute = $false
                $process = [System.Diagnostics.Process]::Start($psi)
                $process.WaitForExit()
                $exitCode = $process.ExitCode
                $process.Dispose()
            } finally {
                Pop-Location
            }
            if ($exitCode -ne 0) {
                Write-Output "FAILED (run) $label"
                $failedCount++
                $failedEntries.Add("$($result.Label)[run]")
            } else {
                $passed++
            }
        }
    }
}

Write-Output ""
Write-Output "=== Demo summary ==="
if ($failedCount -gt 0) {
    Write-Output "Failed demos:"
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
    Write-Output "No demo was run - check the demos directory"
    exit 1
}
Write-Output "passed=$passed failed=0 skipped=$skipped"
Write-Output "All demos completed successfully"
exit 0
