$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path -LiteralPath $PSScriptRoot).Path

$Root = ""
$Rules = ""
$Parity = ""
$parityMode = $false
for ($argIndex = 0; $argIndex -lt $args.Count; $argIndex++) {
    $arg = [string]$args[$argIndex]
    if ($arg -ieq '-Root') {
        if ($argIndex + 1 -ge $args.Count) {
            [Console]::Error.WriteLine("Missing an argument for option -Root")
            exit 2
        }
        $Root = [string]$args[$argIndex + 1]
        $argIndex++
    } elseif ($arg -ieq '-Rules') {
        if ($argIndex + 1 -ge $args.Count) {
            [Console]::Error.WriteLine("Missing an argument for option -Rules")
            exit 2
        }
        $Rules = [string]$args[$argIndex + 1]
        $argIndex++
    } elseif ($arg -ieq '-Parity') {
        $parityMode = $true
        if ($argIndex + 1 -lt $args.Count -and
            -not ([string]$args[$argIndex + 1]).StartsWith('-')) {
            $Parity = [string]$args[$argIndex + 1]
            $argIndex++
        } else {
            $Parity = ""
        }
    } elseif ($arg -ieq '-h' -or $arg -ieq '--help') {
        [Console]::Out.WriteLine("Usage: check-test-stdlib.ps1 [-Root <dir>] [-Rules <file>] [-Parity [<cases-dir>]]")
        exit 0
    } else {
        [Console]::Error.WriteLine("Unknown option: " + $arg)
        [Console]::Error.WriteLine("Usage: check-test-stdlib.ps1 [-Root <dir>] [-Rules <file>] [-Parity [<cases-dir>]]")
        exit 2
    }
}

function Resolve-CallerPath([string]$PathValue) {
    if ([System.IO.Path]::IsPathRooted($PathValue)) {
        return [System.IO.Path]::GetFullPath($PathValue)
    }
    return [System.IO.Path]::GetFullPath($PathValue, (Get-Location).Path)
}

$rootPath = if ([string]::IsNullOrEmpty($Root)) {
    $repoRoot
} else {
    Resolve-CallerPath $Root
}
if (-not (Test-Path -LiteralPath $rootPath -PathType Container)) {
    [Console]::Error.WriteLine("Scan root not found: $Root")
    exit 2
}
$rootPath = (Resolve-Path -LiteralPath $rootPath).Path

$parityPath = $null
if ($parityMode) {
    $parityPath = if ([string]::IsNullOrEmpty($Parity)) {
        Join-Path $repoRoot 'scripts/test-stdlib-policy-cases'
    } else {
        Resolve-CallerPath $Parity
    }
    if (-not (Test-Path -LiteralPath $parityPath -PathType Container)) {
        [Console]::Error.WriteLine("Parity cases directory not found: $parityPath")
        exit 2
    }
    $parityPath = (Resolve-Path -LiteralPath $parityPath).Path
}

$rulesPath = if ($parityMode -or [string]::IsNullOrEmpty($Rules)) {
    Join-Path $repoRoot 'scripts/test-stdlib-policy.txt'
} else {
    Resolve-CallerPath $Rules
}
if (-not (Test-Path -LiteralPath $rulesPath -PathType Leaf)) {
    [Console]::Error.WriteLine("Rules file not found: $rulesPath")
    exit 2
}
$rulesPath = (Resolve-Path -LiteralPath $rulesPath).Path

$gateSource = @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

public static class PolicyGate
{
    private sealed class Rules
    {
        public string HostedEntryPoint = "main";
        public string CompileRequiredFlag = "";
        public string CompileRequiredOptimizationFlag = "";
        public string CompileRequiredNoBuiltinFlag = "";
        public string CompileRequiredNoTreeLoopDistributePatternsFlag = "";
        public string LinkRequiredFlag = "";
        public string LinkRequiredFlagWindows = "";
        public string LinkRequiredStartupWindows = "";
        public string LinkRequiredStartupLinux = "";
        public string LinkRequiredEnvLinux = "";
        public HashSet<string> BannedCHeader = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> AllowedStdHeader = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> SharedForbiddenHeader = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> PlatformMacro = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> ForbiddenCall = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> ForbiddenObject = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> SharedForbiddenObject = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> SharedForbiddenSymbol = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> SeamAllowedCall = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> BuildAllowedImportLib = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> BuildForbiddenFlag = new HashSet<string>(StringComparer.Ordinal);
    }

    private sealed class ScanResult
    {
        public int Audited;
        public int BuildScriptCount;
        public List<string> Findings = new List<string>();
    }

    private static readonly HashSet<string> KnownKeys = new HashSet<string>(StringComparer.Ordinal)
    {
        "hosted_entry_point", "build_compile_required_flag",
        "build_compile_required_optimization_flag",
        "build_compile_required_no_builtin_flag",
        "build_compile_required_no_tree_loop_distribute_patterns_flag",
        "build_link_required_flag",
        "build_link_required_flag_windows", "build_link_required_startup_source_windows",
        "build_link_required_startup_source_linux", "build_link_required_env_source_linux",
        "build_allowed_import_lib", "build_forbidden_flag",
        "banned_c_header", "allowed_std_header",
        "shared_forbidden_header", "platform_macro", "forbidden_call",
        "forbidden_object", "shared_forbidden_object", "shared_forbidden_symbol",
        "seam_allowed_call"
    };

    private static readonly HashSet<string> SingleValuedKeys = new HashSet<string>(StringComparer.Ordinal)
    {
        "hosted_entry_point", "build_compile_required_flag",
        "build_compile_required_optimization_flag",
        "build_compile_required_no_builtin_flag",
        "build_compile_required_no_tree_loop_distribute_patterns_flag",
        "build_link_required_flag",
        "build_link_required_flag_windows", "build_link_required_startup_source_windows",
        "build_link_required_startup_source_linux", "build_link_required_env_source_linux"
    };

    private static bool ReadRules(string path, Rules rules)
    {
        string text;
        try
        {
            text = Encoding.Latin1.GetString(File.ReadAllBytes(path));
        }
        catch (Exception)
        {
            Console.Error.WriteLine("Cannot read rules file: " + path);
            return false;
        }
        text = text.Replace("\r\n", "\n").Replace("\r", "\n");
        HashSet<string> seenSingle = new HashSet<string>(StringComparer.Ordinal);
        foreach (string rawLine in text.Split('\n'))
        {
            string line = TrimAscii(rawLine);
            if (line.Length == 0 || line[0] == '#')
                continue;
            int eq = line.IndexOf('=');
            if (eq < 0)
            {
                Console.Error.WriteLine("Malformed rule line: " + line);
                return false;
            }
            string key = TrimAscii(line.Substring(0, eq));
            string val = TrimAscii(line.Substring(eq + 1));
            if (!KnownKeys.Contains(key))
            {
                Console.Error.WriteLine("Unknown rule key: " + key);
                return false;
            }
            if (SingleValuedKeys.Contains(key))
            {
                if (seenSingle.Contains(key))
                {
                    Console.Error.WriteLine("Duplicate single-valued rule key: " + key);
                    return false;
                }
                seenSingle.Add(key);
            }
            if (val.Length == 0)
                continue;
            switch (key)
            {
                case "hosted_entry_point": rules.HostedEntryPoint = val; break;
                case "build_compile_required_flag": rules.CompileRequiredFlag = val; break;
                case "build_compile_required_optimization_flag": rules.CompileRequiredOptimizationFlag = val; break;
                case "build_compile_required_no_builtin_flag": rules.CompileRequiredNoBuiltinFlag = val; break;
                case "build_compile_required_no_tree_loop_distribute_patterns_flag": rules.CompileRequiredNoTreeLoopDistributePatternsFlag = val; break;
                case "build_link_required_flag": rules.LinkRequiredFlag = val; break;
                case "build_link_required_flag_windows": rules.LinkRequiredFlagWindows = val; break;
                case "build_link_required_startup_source_windows": rules.LinkRequiredStartupWindows = val; break;
                case "build_link_required_startup_source_linux": rules.LinkRequiredStartupLinux = val; break;
                case "build_link_required_env_source_linux": rules.LinkRequiredEnvLinux = val; break;
                case "build_allowed_import_lib": rules.BuildAllowedImportLib.Add(val); break;
                case "build_forbidden_flag": rules.BuildForbiddenFlag.Add(val); break;
                case "banned_c_header": rules.BannedCHeader.Add(val); break;
                case "allowed_std_header": rules.AllowedStdHeader.Add(val); break;
                case "shared_forbidden_header": rules.SharedForbiddenHeader.Add(val.ToLowerInvariant()); break;
                case "platform_macro": rules.PlatformMacro.Add(val); break;
                case "forbidden_call": rules.ForbiddenCall.Add(val); break;
                case "forbidden_object": rules.ForbiddenObject.Add(val); break;
                case "shared_forbidden_object": rules.SharedForbiddenObject.Add(val); break;
                case "shared_forbidden_symbol": rules.SharedForbiddenSymbol.Add(val); break;
                case "seam_allowed_call": rules.SeamAllowedCall.Add(val); break;
            }
        }
        return true;
    }

    private static string TrimAscii(string s)
    {
        int start = 0;
        int end = s.Length;
        while (start < end && IsAsciiWs(s[start]))
            start++;
        while (end > start && IsAsciiWs(s[end - 1]))
            end--;
        return s.Substring(start, end - start);
    }

    private static bool IsAsciiWs(char c)
    {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
    }

    private sealed class ScanContext
    {
        public string Root;
        public Rules Rules;
        public HashSet<string> FileExists = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> ArchBasenames = new HashSet<string>(StringComparer.Ordinal);
        public List<string> Scanned = new List<string>();
        public List<string> BuildScripts = new List<string>();
        public Dictionary<string, List<string>> SuiteIncludeDirs = new Dictionary<string, List<string>>(StringComparer.Ordinal);
        public HashSet<string> FileRules = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> AllFindings = new HashSet<string>(StringComparer.Ordinal);

        public void AddFinding(string rule)
        {
            FileRules.Add(rule);
        }

        public void FinishFile(string rel)
        {
            foreach (string rule in FileRules)
                AllFindings.Add(rel + "\t" + rule);
            FileRules.Clear();
        }

        public void AddRawFinding(string rel, string rule)
        {
            AllFindings.Add(rel + "\t" + rule);
        }
    }

    public static int Execute(string root, string rulesPath, bool parityMode, string parityDir)
    {
        Rules rules = new Rules();
        if (!ReadRules(rulesPath, rules))
            return 2;
        if (parityMode)
            return RunParity(rules, rulesPath, parityDir);
        ScanResult result = Scan(root, rules);
        return EmitResult(result);
    }

    private static int EmitResult(ScanResult result)
    {
        if (result.Audited == 0)
        {
            Console.WriteLine("No suite-built test source found to audit");
            return 1;
        }
        if (result.Findings.Count > 0)
        {
            foreach (string finding in result.Findings)
                Console.WriteLine(finding);
            return 1;
        }
        Console.WriteLine("Test source policy check passed (" + result.Audited + " files audited, " + result.BuildScriptCount + " build scripts audited)");
        return 0;
    }

    private static ScanContext BuildContext(string root, Rules rules)
    {
        string scanRoot = root.Replace('\\', '/').TrimEnd('/');
        if (scanRoot.Length == 0)
            scanRoot = "/";
        ScanContext ctx = new ScanContext { Root = scanRoot, Rules = rules };
        foreach (string sub in new[] { "include", "src", "tests", "arch" })
        {
            string dir = root.TrimEnd('\\', '/') + Path.DirectorySeparatorChar + sub;
            if (!Directory.Exists(dir))
                continue;
            IEnumerable<string> files;
            try
            {
                files = Directory.EnumerateFiles(dir, "*", SearchOption.AllDirectories);
            }
            catch (Exception)
            {
                continue;
            }
            foreach (string full in files)
            {
                string rel = Path.GetRelativePath(root, full).Replace('\\', '/');
                if (rel.StartsWith("../", StringComparison.Ordinal) || rel == "..")
                    continue;
                ctx.FileExists.Add(rel);
                if (rel.StartsWith("arch/", StringComparison.Ordinal))
                {
                    string baseName = rel.Substring(rel.LastIndexOf('/') + 1);
                    string lower = baseName.ToLowerInvariant();
                    if (lower.EndsWith(".h", StringComparison.Ordinal))
                        ctx.ArchBasenames.Add(lower);
                }
                if (rel.StartsWith("tests/", StringComparison.Ordinal))
                {
                    string baseName = rel.Substring(rel.LastIndexOf('/') + 1);
                    if (baseName.EndsWith(".c", StringComparison.Ordinal) ||
                        baseName.EndsWith(".h", StringComparison.Ordinal))
                        ctx.Scanned.Add(rel);
                    if (Regex.IsMatch(rel, "^tests/[^/]+/build-[^/]*-amd64[^/]*\\.(sh|bat)$"))
                        ctx.BuildScripts.Add(rel);
                }
            }
        }
        ctx.Scanned.Sort(StringComparer.Ordinal);
        ctx.BuildScripts.Sort(StringComparer.Ordinal);
        return ctx;
    }

    private static void ScanBuildScript(ScanContext ctx, string rel)
    {
        string full = Path.Combine(ctx.Root.Replace('/', Path.DirectorySeparatorChar),
                                   rel.Replace('/', Path.DirectorySeparatorChar));
        string text = ReadWhole(full);
        string kind = rel.EndsWith(".bat", StringComparison.Ordinal) ? "bat" : "sh";
        string rest = rel.StartsWith("tests/", StringComparison.Ordinal) ? rel.Substring("tests/".Length) : rel;
        int slash = rest.IndexOf('/');
        string suite = slash > 0 ? rest.Substring(0, slash) : rest;
        if (!ctx.SuiteIncludeDirs.ContainsKey(suite))
            ctx.SuiteIncludeDirs[suite] = new List<string>();
        BuildParser parser = new BuildParser(ctx, rel, suite, kind);
        parser.Run(text);
    }

    private static ScanResult Scan(string root, Rules rules)
    {
        ScanContext ctx = BuildContext(root, rules);
        foreach (string rel in ctx.BuildScripts)
            ScanBuildScript(ctx, rel);
        foreach (string rel in ctx.Scanned)
        {
            string baseName = rel.Substring(rel.LastIndexOf('/') + 1);
            bool seam = baseName.Contains("_linux", StringComparison.Ordinal) ||
                        baseName.Contains("_windows", StringComparison.Ordinal);
            ScanResultHolder.Audited++;
            ProcessFile(ctx, root, rel, seam);
        }
        ScanResult result = new ScanResult { Audited = ScanResultHolder.Audited, BuildScriptCount = ctx.BuildScripts.Count };
        List<Finding> findings = new List<Finding>();
        foreach (string key in ctx.AllFindings)
        {
            int tab = key.IndexOf('\t');
            findings.Add(new Finding(key.Substring(0, tab), key.Substring(tab + 1)));
        }
        findings.Sort((a, b) =>
        {
            int cmp = StringComparer.Ordinal.Compare(a.Path, b.Path);
            return cmp != 0 ? cmp : StringComparer.Ordinal.Compare(a.Rule, b.Rule);
        });
        foreach (Finding finding in findings)
            result.Findings.Add(finding.ToString());
        ScanResultHolder.Audited = 0;
        return result;
    }

    private static class ScanResultHolder
    {
        public static int Audited;
    }

    private sealed class Finding
    {
        public string Path;
        public string Rule;
        public Finding(string path, string rule) { Path = path; Rule = rule; }
        public override string ToString() { return Path + ":" + Rule; }
    }

    private static void ProcessFile(ScanContext ctx, string root, string rel, bool seam)
    {
        string full = Path.Combine(root, rel.Replace('/', Path.DirectorySeparatorChar));
        string text;
        try
        {
            text = Encoding.Latin1.GetString(File.ReadAllBytes(full));
        }
        catch (Exception)
        {
            return;
        }
        if (text.Length == 0)
            return;
        text = text.Replace("\r\n", "\n").Replace("\r", "\n").Replace("\\\n", "");
        string dir = rel.Contains('/') ? rel.Substring(0, rel.LastIndexOf('/')) : "";
        string suite = "";
        if (Regex.IsMatch(dir, "^tests/[^/]+$"))
        {
            suite = dir.Substring("tests/".Length);
        }
        else if (dir.StartsWith("tests/", StringComparison.Ordinal))
        {
            string rest = dir.Substring("tests/".Length);
            int slash = rest.IndexOf('/');
            if (slash > 0)
                suite = rest.Substring(0, slash);
        }
        LoadSuiteDirs(ctx, suite);
        ScanText(ctx, text, seam, dir, suite, rel);
        ctx.FinishFile(rel);
    }

    private static void LoadSuiteDirs(ScanContext ctx, string suite)
    {
        if (string.IsNullOrEmpty(suite) || ctx.SuiteIncludeDirs.ContainsKey(suite))
            return;
        List<string> dirs = new List<string>();
        ctx.SuiteIncludeDirs[suite] = dirs;
        foreach (string rel in ctx.BuildScripts)
        {
            string rest = rel.Substring("tests/".Length);
            int slash = rest.IndexOf('/');
            if (slash <= 0)
                continue;
            if (rel.Substring(0, rel.LastIndexOf('/')) != "tests/" + suite)
                // still allow files directly under tests/<suite> only
                continue;
            string fileName = rel.Substring(rel.LastIndexOf('/') + 1);
            if (!Regex.IsMatch(fileName, "^build-.*-amd64.*\\.(sh|bat)$"))
                continue;
            ParseBuildScriptDirs(ctx, suite, rel, dirs);
        }
    }

    private static string ReadWhole(string full)
    {
        try { return Encoding.Latin1.GetString(File.ReadAllBytes(full)); }
        catch (Exception) { return ""; }
    }

    private static void ParseBuildScriptDirs(ScanContext ctx, string suite, string scriptRel, List<string> dirs)
    {
        string full = Path.Combine(ctx.Root.Replace('/', Path.DirectorySeparatorChar), scriptRel.Replace('/', Path.DirectorySeparatorChar));
        string text = ReadWhole(full).Replace("\r", "\n");
        int pos = 0;
        int len = text.Length;
        while (pos < len)
        {
            int p1 = text.IndexOf("-I", pos, StringComparison.Ordinal);
            int p2 = text.IndexOf("/I", pos, StringComparison.Ordinal);
            int flagPos;
            if (p1 < 0 && p2 < 0) break;
            if (p1 < 0) flagPos = p2;
            else if (p2 < 0) flagPos = p1;
            else flagPos = Math.Min(p1, p2);
            char before = flagPos > 0 ? text[flagPos - 1] : '\0';
            if (before != '\0' && before != ' ' && before != '\t' && before != '"' && before != '\'' && before != '=')
            {
                pos = flagPos + 2;
                continue;
            }
            int after = flagPos + 2;
            while (after < len && (text[after] == ' ' || text[after] == '\t'))
                after++;
            if (after >= len) break;
            string val;
            char c = text[after];
            if (c == '"' || c == '\'')
            {
                int k = text.IndexOf(c, after + 1);
                if (k < 0) break;
                val = text.Substring(after + 1, k - after - 1);
                pos = k + 1;
            }
            else
            {
                int k = after;
                while (k < len && text[k] != ' ' && text[k] != '\t' && text[k] != '\n' && text[k] != '\r')
                    k++;
                val = text.Substring(after, k - after);
                pos = k;
            }
            string dir = ExpandIncludeDir(ctx, val, suite);
            if (!string.IsNullOrEmpty(dir) && !dirs.Contains(dir))
                dirs.Add(dir);
        }
    }

    private static string ReplaceLiteral(string s, string pat, string repl)
    {
        if (string.IsNullOrEmpty(pat)) return s;
        return s.Replace(pat, repl);
    }

    private static string ReplaceVarCi(string s, string name, string repl)
    {
        return Regex.Replace(s, "%" + Regex.Escape(name) + "%", _ => repl, RegexOptions.IgnoreCase);
    }

    private static string NormalizeRoot(string root)
    {
        string r = root.Replace('\\', '/');
        while (r.Length > 1 && r.EndsWith("/", StringComparison.Ordinal))
            r = r.Substring(0, r.Length - 1);
        return r;
    }

    private static string ExpandIncludeDir(ScanContext ctx, string raw, string suite)
    {
        string root = NormalizeRoot(ctx.Root);
        string v = raw.Replace('\\', '/');
        v = ReplaceLiteral(v, "${PROJECT_ROOT}", root);
        v = ReplaceLiteral(v, "${SCRIPT_DIR}", root + "/tests/" + suite);
        v = ReplaceLiteral(v, "$PROJECT_ROOT", root);
        v = ReplaceLiteral(v, "$SCRIPT_DIR", root + "/tests/" + suite);
        v = ReplaceLiteral(v, "%~dp0", root + "/tests/" + suite + "/");
        v = ReplaceVarCi(v, "PROJECT_ROOT", root);
        v = ReplaceVarCi(v, "SCRIPT_DIR", root + "/tests/" + suite);
        if (v.Length == 0 || v.Contains('$') || v.Contains('%'))
            return "";
        if (v.StartsWith("/", StringComparison.Ordinal) || Regex.IsMatch(v, "^[A-Za-z]:/"))
            return CollapseAbsoluteToRelative(v, root);
        return CombineRaw("tests/" + suite, v);
    }

    private static string CollapseAbsoluteToRelative(string value, string root)
    {
        string normalized = NormalizeAbs(value);
        string normalizedRoot = NormalizeAbs(root);
        if (normalized == normalizedRoot)
            return "";
        string prefix = normalizedRoot + "/";
        if (normalized.StartsWith(prefix, StringComparison.Ordinal))
            return normalized.Substring(prefix.Length);
        return "";
    }

    private static string NormalizeAbs(string value)
    {
        string s = value.Replace('\\', '/');
        string[] parts = s.Split('/');
        List<string> stack = new List<string>();
        string drive = "";
        int start = 0;
        if (parts.Length > 0 && Regex.IsMatch(parts[0], "^[A-Za-z]:$"))
        {
            drive = parts[0];
            start = 1;
        }
        for (int i = start; i < parts.Length; i++)
        {
            string p = parts[i];
            if (p.Length == 0 || p == ".") continue;
            if (p == "..")
            {
                if (stack.Count > 0 && stack[stack.Count - 1] != "..")
                    stack.RemoveAt(stack.Count - 1);
                else
                    stack.Add("..");
            }
            else stack.Add(p);
        }
        string outStr = drive;
        for (int i = 0; i < stack.Count; i++)
        {
            if (outStr.Length > 0) outStr += "/";
            outStr += stack[i];
        }
        if (outStr.Length == 0) outStr = "/";
        return outStr;
    }

    private static string CollapseRaw(string value)
    {
        string s = value.Replace('\\', '/');
        string[] parts = s.Split('/');
        List<string> stack = new List<string>();
        foreach (string p in parts)
        {
            if (p.Length == 0 || p == ".") continue;
            if (p == "..")
            {
                if (stack.Count > 0 && stack[stack.Count - 1] != "..")
                    stack.RemoveAt(stack.Count - 1);
                else
                    stack.Add("..");
            }
            else stack.Add(p);
        }
        return string.Join("/", stack);
    }

    private static string CombineRaw(string baseRel, string value)
    {
        string combined = string.IsNullOrEmpty(baseRel) ? value : baseRel + "/" + value;
        string norm = CollapseRaw(combined);
        if (norm == ".." || norm.StartsWith("../", StringComparison.Ordinal))
            return "";
        return norm;
    }

    private static (string path, bool escaped) CombineComponents(string baseRel, List<string> comps)
    {
        List<string> stack = new List<string>();
        if (!string.IsNullOrEmpty(baseRel))
        {
            foreach (string p in baseRel.Split('/'))
            {
                if (p.Length == 0 || p == ".") continue;
                if (p == "..")
                {
                    if (stack.Count > 0 && stack[stack.Count - 1] != "..")
                        stack.RemoveAt(stack.Count - 1);
                    else stack.Add("..");
                }
                else stack.Add(p);
            }
        }
        bool escaped = false;
        foreach (string p in comps)
        {
            if (p == "..")
            {
                if (stack.Count > 0 && stack[stack.Count - 1] != "..")
                    stack.RemoveAt(stack.Count - 1);
                else escaped = true;
            }
            else if (p.Length != 0 && p != ".")
                stack.Add(p);
        }
        return (string.Join("/", stack), escaped);
    }

    private static void NormalizeInclude(string raw, out List<string> comps, out string norm, out bool abs)
    {
        string s = TrimAscii(raw).Replace('\\', '/');
        abs = s.StartsWith("/", StringComparison.Ordinal) || Regex.IsMatch(s, "^[A-Za-z]:/");
        List<string> stack = new List<string>();
        foreach (string p in s.Split('/'))
        {
            if (p.Length == 0 || p == ".") continue;
            if (p == "..")
            {
                if (stack.Count > 0 && stack[stack.Count - 1] != "..")
                    stack.RemoveAt(stack.Count - 1);
                else stack.Add("..");
            }
            else stack.Add(p);
        }
        comps = stack;
        norm = string.Join("/", stack);
    }

    private static bool BannedHeaderMatches(List<string> comps, Rules rules)
    {
        int start = 0;
        while (start < comps.Count && comps[start] == "..")
            start++;
        if (comps.Count - start != 1)
            return false;
        return rules.BannedCHeader.Contains(comps[start]);
    }

    private static bool SharedForbiddenHeaderMatches(List<string> comps, Rules rules)
    {
        int start = 0;
        while (start < comps.Count && comps[start] == "..")
            start++;
        List<string> rest = comps.GetRange(start, comps.Count - start);
        string path = string.Join("/", rest).ToLowerInvariant();
        return rules.SharedForbiddenHeader.Contains(path);
    }

    private static bool HasPrefix(string p, string prefix)
    {
        return p.Length >= prefix.Length && p.StartsWith(prefix, StringComparison.Ordinal);
    }

    private static void ProcessInclude(ScanContext ctx, string raw, char form, bool seam, string dir, string suite)
    {
        NormalizeInclude(raw, out List<string> comps, out string norm, out bool abs);
        if (seam)
        {
            if (BannedHeaderMatches(comps, ctx.Rules))
                ctx.AddFinding("banned-header");
            return;
        }
        if (abs)
        {
            ctx.AddFinding("shared-outside-root-include");
            return;
        }
        var combinedDir = CombineComponents(dir, comps);
        if (combinedDir.escaped)
        {
            ctx.AddFinding("shared-outside-root-include");
            return;
        }
        if (BannedHeaderMatches(comps, ctx.Rules))
        {
            ctx.AddFinding("banned-header");
            return;
        }
        if (SharedForbiddenHeaderMatches(comps, ctx.Rules))
        {
            ctx.AddFinding("shared-forbidden-header");
            return;
        }
        if (form == '<')
        {
            if (ctx.Rules.AllowedStdHeader.Contains(norm))
                return;
            ctx.AddFinding("shared-forbidden-header");
            return;
        }

        string cand = "";
        var candDir = CombineComponents(dir, comps);
        if (!candDir.escaped && ctx.FileExists.Contains(candDir.path))
            cand = candDir.path;
        if (cand.Length == 0 && !string.IsNullOrEmpty(suite) &&
            ctx.SuiteIncludeDirs.TryGetValue(suite, out List<string> suiteDirs))
        {
            foreach (string baseRel in suiteDirs)
            {
                var c = CombineComponents(baseRel, comps);
                if (!c.escaped && ctx.FileExists.Contains(c.path))
                {
                    cand = c.path;
                    break;
                }
            }
        }
        if (cand.Length == 0)
        {
            var c = CombineComponents("include", comps);
            if (!c.escaped && ctx.FileExists.Contains(c.path))
                cand = c.path;
        }
        bool underInclude = cand.Length > 0 && HasPrefix(cand, "include/");
        if (!underInclude)
        {
            bool arch = comps.Contains("arch");
            if (!arch && cand.Length > 0 && HasPrefix(cand, "arch/"))
                arch = true;
            if (!arch && cand.Length == 0)
            {
                var d = CombineComponents(dir, comps);
                if (!d.escaped && HasPrefix(d.path, "arch/"))
                    arch = true;
            }
            if (!arch && cand.Length == 0 && !string.IsNullOrEmpty(suite) &&
                ctx.SuiteIncludeDirs.TryGetValue(suite, out List<string> suiteDirs2))
            {
                foreach (string baseRel in suiteDirs2)
                {
                    var c = CombineComponents(baseRel, comps);
                    if (!c.escaped && HasPrefix(c.path, "arch/"))
                    {
                        arch = true;
                        break;
                    }
                }
            }
            if (!arch)
            {
                string baseName = comps.Count > 0 ? comps[comps.Count - 1] : "";
                if (ctx.ArchBasenames.Contains(baseName.ToLowerInvariant()))
                    arch = true;
            }
            if (arch)
            {
                ctx.AddFinding("shared-os-or-arch-header");
                return;
            }
        }
        if (cand.Length > 0 &&
            (HasPrefix(cand, "include/fundamental/") || HasPrefix(cand, "src/") || HasPrefix(cand, "tests/")))
            return;
        ctx.AddFinding("shared-unresolved-include");
    }

    private static bool IsIdentStart(char c)
    {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
    }
    private static bool IsIdentChar(char c)
    {
        return IsIdentStart(c) || (c >= '0' && c <= '9');
    }

    private static int SkipString(string text, int pos, char quote)
    {
        int i = pos + 1;
        while (i < text.Length)
        {
            char c = text[i];
            if (c == '\\') { i += 2; continue; }
            if (c == quote) return i + 1;
            i++;
        }
        return i;
    }

    private static int SkipLineComment(string text, int pos)
    {
        int i = pos + 2;
        while (i < text.Length)
        {
            if (text[i] == '\n') return i;
            i++;
        }
        return i;
    }

    private static int SkipBlockCommentPlain(string text, int pos)
    {
        int i = pos + 2;
        while (i < text.Length)
        {
            if (text[i] == '*' && i + 1 < text.Length && text[i + 1] == '/')
                return i + 2;
            i++;
        }
        return i;
    }

    private static bool LookaheadCall(string text, int pos)
    {
        int k = pos;
        while (k < text.Length)
        {
            char c = text[k];
            if (IsAsciiWs(c)) { k++; continue; }
            if (c == '/' && k + 1 < text.Length && text[k + 1] == '/')
            {
                k = SkipLineComment(text, k);
                continue;
            }
            if (c == '/' && k + 1 < text.Length && text[k + 1] == '*')
            {
                k = SkipBlockCommentPlain(text, k);
                continue;
            }
            if (c == '"' || c == '\'')
            {
                k = SkipString(text, k, c);
                continue;
            }
            return c == '(';
        }
        return false;
    }

    private static bool LineHasPlatformMacro(string rest, Rules rules)
    {
        int len = rest.Length;
        int i = 0;
        while (i < len)
        {
            char c = rest[i];
            if (c == '"' || c == '\'')
            {
                i = SkipString(rest, i, c);
                continue;
            }
            if (c == '/' && i + 1 < len && rest[i + 1] == '/')
                return false;
            if (c == '/' && i + 1 < len && rest[i + 1] == '*')
            {
                i = SkipBlockCommentPlain(rest, i);
                continue;
            }
            if (IsIdentStart(c))
            {
                int j = i + 1;
                while (j < len && IsIdentChar(rest[j])) j++;
                string name = rest.Substring(i, j - i);
                if (rules.PlatformMacro.Contains(name))
                    return true;
                i = j;
                continue;
            }
            i++;
        }
        return false;
    }

    private static int ParseDirective(ScanContext ctx, string text, int pos, bool seam, string dir, string suite)
    {
        int nl = text.IndexOf('\n', pos);
        int end = nl < 0 ? text.Length : nl;
        string line = text.Substring(pos, end - pos);
        int i = 1;
        int L = line.Length;
        while (i < L && (line[i] == ' ' || line[i] == '\t')) i++;
        int kwStart = i;
        while (i < L && IsIdentChar(line[i])) i++;
        int kwEnd = i;
        if (kwEnd <= kwStart) return 0;
        string kw = line.Substring(kwStart, kwEnd - kwStart);
        if (kw == "include")
        {
            while (i < L && (line[i] == ' ' || line[i] == '\t')) i++;
            if (i < L)
            {
                char c = line[i];
                if (c == '<' || c == '"')
                {
                    char close = c == '<' ? '>' : '"';
                    int closeIdx = line.IndexOf(close, i + 1);
                    if (closeIdx >= 0)
                    {
                        string raw = line.Substring(i + 1, closeIdx - i - 1);
                        ProcessInclude(ctx, raw, c, seam, dir, suite);
                    }
                }
            }
            return (end < text.Length) ? end : text.Length + 1;
        }
        if (kw == "if" || kw == "ifdef" || kw == "ifndef" || kw == "elif")
        {
            if (seam) return 0;
            string rest = line.Substring(kwEnd);
            if (LineHasPlatformMacro(rest, ctx.Rules))
                ctx.AddFinding("shared-platform-conditional");
        }
        return 0;
    }

    private static void ScanText(ScanContext ctx, string text, bool seam, string dir, string suite, string rel)
    {
        int len = text.Length;
        int i = 0;
        bool lineOnlySpace = true;
        while (i < len)
        {
            char c = text[i];
            if (c == '\n') { lineOnlySpace = true; i++; continue; }
            if (lineOnlySpace && c == '#')
            {
                int skipTo = ParseDirective(ctx, text, i, seam, dir, suite);
                if (skipTo > 0)
                {
                    lineOnlySpace = false;
                    i = skipTo;
                    continue;
                }
                lineOnlySpace = false;
                i++;
                continue;
            }
            if (c == ' ' || c == '\t' || c == '\f' || c == '\v') { i++; continue; }
            if (c == '/' && i + 1 < len && text[i + 1] == '/')
            {
                i = SkipLineComment(text, i);
                continue;
            }
            if (c == '/' && i + 1 < len && text[i + 1] == '*')
            {
                i += 2;
                while (i < len)
                {
                    if (text[i] == '\n') { lineOnlySpace = true; i++; continue; }
                    if (text[i] == '*' && i + 1 < len && text[i + 1] == '/') { i += 2; break; }
                    i++;
                }
                continue;
            }
            if (c == '"' || c == '\'')
            {
                lineOnlySpace = false;
                i = SkipString(text, i, c);
                continue;
            }
            if (IsIdentStart(c))
            {
                lineOnlySpace = false;
                int j = i + 1;
                while (j < len && IsIdentChar(text[j])) j++;
                string name = text.Substring(i, j - i);
                bool isCall = LookaheadCall(text, j);
                if (isCall && name == ctx.Rules.HostedEntryPoint)
                    ctx.AddFinding("hosted-main");
                if (isCall && ctx.Rules.ForbiddenCall.Contains(name))
                    ctx.AddFinding("forbidden-call");
                else if (isCall && ctx.Rules.SeamAllowedCall.Contains(name))
                {
                    if (!seam) ctx.AddFinding("forbidden-call");
                }
                else if (ctx.Rules.ForbiddenObject.Contains(name))
                    ctx.AddFinding("forbidden-object");
                if (!seam && ctx.Rules.SharedForbiddenObject.Contains(name))
                    ctx.AddFinding("shared-forbidden-object");
                if (!seam && ctx.Rules.SharedForbiddenSymbol.Contains(name))
                    ctx.AddFinding("shared-forbidden-symbol");
                i = j;
                continue;
            }
            lineOnlySpace = false;
            i++;
        }
    }

    private sealed class BuildParser
    {
        private const string Sent = "\u0001ROOT\u0001";
        private readonly ScanContext ctx;
        private readonly string rel;
        private readonly string suite;
        private readonly string kind;
        private readonly Dictionary<string, string> scalarVars = new Dictionary<string, string>(StringComparer.Ordinal);
        private readonly HashSet<string> arrayVars = new HashSet<string>(StringComparer.Ordinal);
        private readonly Dictionary<string, List<string>> arrayVals = new Dictionary<string, List<string>>(StringComparer.Ordinal);
        private List<string> tokens = new List<string>();
        private string cur = "";
        private bool curStarted;
        private bool splitMode;
        private bool unsup;
        private bool heredocBad;
        private int nextI;

        public BuildParser(ScanContext ctx, string rel, string suite, string kind)
        {
            this.ctx = ctx;
            this.rel = rel;
            this.suite = suite;
            this.kind = kind;
        }

        private void AddRule(string rule)
        {
            ctx.AddRawFinding(rel, rule);
        }

        private static string TrimWs(string s)
        {
            return s.Trim(' ', '\t', '\n', '\r');
        }

        private static bool IsWs(char c)
        {
            return c == ' ' || c == '\t' || c == '\n' || c == '\r';
        }

        private static bool IsAbsoluteDrive(string s)
        {
            return s.Length >= 3 &&
                   ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z')) &&
                   s[1] == ':' && s[2] == '/';
        }

        private static bool IsIdentifier(string s)
        {
            if (string.IsNullOrEmpty(s) || !IsIdentStart(s[0]))
                return false;
            for (int i = 1; i < s.Length; i++)
            {
                if (!IsIdentChar(s[i]))
                    return false;
            }
            return true;
        }

        private string NormPath(string value, string suiteName)
        {
            string s = value.Replace('\\', '/');
            bool anchored = false;
            if (s.Length >= Sent.Length && s.StartsWith(Sent, StringComparison.Ordinal))
            {
                anchored = true;
                s = s.Substring(Sent.Length);
            }
            else if (s.StartsWith("/", StringComparison.Ordinal) || IsAbsoluteDrive(s))
            {
                return "";
            }
            List<string> st = new List<string>();
            if (!anchored)
            {
                if (!string.IsNullOrEmpty(suiteName))
                {
                    st.Add("tests");
                    st.Add(suiteName);
                }
                else
                {
                    st.Add("tests");
                }
            }
            foreach (string p in s.Split('/'))
            {
                if (p.Length == 0 || p == ".")
                    continue;
                if (p == "..")
                {
                    if (st.Count > 0)
                        st.RemoveAt(st.Count - 1);
                    else
                        return "";
                }
                else
                {
                    st.Add(p);
                }
            }
            return string.Join("/", st);
        }

        private void AddSuiteDir(string dir)
        {
            if (string.IsNullOrEmpty(dir))
                return;
            if (!ctx.SuiteIncludeDirs.TryGetValue(suite, out List<string> dirs))
            {
                dirs = new List<string>();
                ctx.SuiteIncludeDirs[suite] = dirs;
            }
            if (!dirs.Contains(dir))
                dirs.Add(dir);
        }

        private void TokReset()
        {
            tokens = new List<string>();
            cur = "";
            curStarted = false;
        }

        private void TokFlush()
        {
            if (curStarted)
                tokens.Add(cur);
            cur = "";
            curStarted = false;
        }

        private void TokAppendScalar(string val, bool quoted)
        {
            if (val.Length == 0)
            {
                if (quoted)
                    curStarted = true;
                return;
            }
            if (quoted || !splitMode)
            {
                cur += val;
                curStarted = true;
                return;
            }
            int len = val.Length;
            int i = 0;
            while (i < len)
            {
                char c = val[i];
                if (IsWs(c))
                {
                    if (curStarted)
                        TokFlush();
                    i++;
                    continue;
                }
                int j = i;
                while (j < len && !IsWs(val[j]))
                    j++;
                cur += val.Substring(i, j - i);
                curStarted = true;
                i = j;
                if (i < len)
                    TokFlush();
            }
        }

        private void TokExpandArray(string name, bool quoted)
        {
            if (!arrayVals.TryGetValue(name, out List<string> elems) || elems.Count == 0)
                return;
            for (int k = 0; k < elems.Count; k++)
            {
                string val = elems[k];
                if (k == 0 && curStarted)
                {
                    cur += val;
                    TokFlush();
                }
                else
                {
                    tokens.Add(val);
                }
            }
        }

        private string LookupScalar(string name)
        {
            if (arrayVars.Contains(name))
            {
                unsup = true;
                return "";
            }
            if (scalarVars.TryGetValue(name, out string val))
                return val;
            if (kind == "sh")
            {
                if (name == "SCRIPT_DIR")
                    return Sent + "/tests/" + suite;
                if (name == "PROJECT_ROOT" || name == "ROOT")
                    return Sent;
            }
            else
            {
                string lname = name.ToLowerInvariant();
                if (lname == "script_dir")
                    return Sent + "/tests/" + suite + "/";
                if (lname == "project_root" || lname == "root")
                    return Sent;
            }
            unsup = true;
            return "";
        }

        private void ShHandleDollar(string text, int i, bool quoted)
        {
            int len = text.Length;
            int j = i + 1;
            if (j >= len)
            {
                unsup = true;
                nextI = j;
                return;
            }
            char c = text[j];
            if (c == '(')
            {
                unsup = true;
                int depth = 1;
                int k = j + 1;
                int q = 0;
                while (k < len)
                {
                    char cc = text[k];
                    if (q == 1)
                    {
                        if (cc == '\'')
                            q = 0;
                        k++;
                        continue;
                    }
                    if (q == 2)
                    {
                        if (cc == '\\')
                        {
                            k += 2;
                            continue;
                        }
                        if (cc == '"')
                            q = 0;
                        k++;
                        continue;
                    }
                    if (cc == '\'')
                    {
                        q = 1;
                        k++;
                        continue;
                    }
                    if (cc == '"')
                    {
                        q = 2;
                        k++;
                        continue;
                    }
                    if (cc == '(')
                        depth++;
                    else if (cc == ')')
                    {
                        depth--;
                        if (depth == 0)
                        {
                            k++;
                            break;
                        }
                    }
                    k++;
                }
                nextI = k;
                return;
            }
            if (c == '{')
            {
                int k = j + 1;
                while (k < len && text[k] != '}')
                    k++;
                if (k >= len)
                {
                    unsup = true;
                    nextI = len + 1;
                    return;
                }
                string content = text.Substring(j + 1, k - j - 1);
                nextI = k + 1;
                string arrSub = "";
                string name;
                if (IsIdentifier(content))
                {
                    name = content;
                }
                else if (content.EndsWith("[@]", StringComparison.Ordinal) ||
                         content.EndsWith("[*]", StringComparison.Ordinal))
                {
                    string cand = content.Substring(0, content.Length - 3);
                    if (!IsIdentifier(cand))
                    {
                        unsup = true;
                        return;
                    }
                    arrSub = content.Substring(content.Length - 2, 1);
                    name = cand;
                }
                else
                {
                    unsup = true;
                    return;
                }
                if (arrSub.Length != 0)
                {
                    if (!arrayVars.Contains(name))
                    {
                        unsup = true;
                        return;
                    }
                    if (!quoted)
                    {
                        unsup = true;
                        return;
                    }
                    TokExpandArray(name, quoted);
                    return;
                }
                string val = LookupScalar(name);
                if (unsup)
                    return;
                TokAppendScalar(val, quoted);
                return;
            }
            if (IsIdentStart(c))
            {
                int k = j;
                while (k < len && IsIdentChar(text[k]))
                    k++;
                string name = text.Substring(j, k - j);
                nextI = k;
                string val = LookupScalar(name);
                if (unsup)
                    return;
                TokAppendScalar(val, quoted);
                return;
            }
            unsup = true;
            nextI = j + 1;
        }

        private void ShParseValue(string text, bool splitWs)
        {
            TokReset();
            splitMode = splitWs;
            int len = text.Length;
            int i = 0;
            int state = 0;
            while (i < len)
            {
                char c = text[i];
                if (state == 1)
                {
                    if (c == '\'')
                    {
                        state = 0;
                        i++;
                    }
                    else
                    {
                        cur += c;
                        curStarted = true;
                        i++;
                    }
                    continue;
                }
                if (state == 2)
                {
                    if (c == '"')
                    {
                        state = 0;
                        i++;
                    }
                    else if (c == '\\')
                    {
                        if (i + 1 < len)
                        {
                            char next = text[i + 1];
                            if (next == '\n')
                            {
                                i += 2;
                                continue;
                            }
                            if (next == '$' || next == '"' || next == '\\' || next == '`')
                            {
                                cur += next;
                                curStarted = true;
                                i += 2;
                            }
                            else
                            {
                                cur += c;
                                cur += next;
                                curStarted = true;
                                i += 2;
                            }
                        }
                        else
                        {
                            i++;
                        }
                    }
                    else if (c == '`')
                    {
                        unsup = true;
                        int bt = text.IndexOf('`', i + 1);
                        if (bt >= 0)
                            i = bt + 1;
                        else
                            i = len;
                        curStarted = true;
                    }
                    else if (c == '$')
                    {
                        ShHandleDollar(text, i, true);
                        i = nextI;
                    }
                    else
                    {
                        cur += c;
                        curStarted = true;
                        i++;
                    }
                    continue;
                }
                if (IsWs(c))
                {
                    if (splitWs)
                    {
                        if (curStarted)
                            TokFlush();
                        i++;
                    }
                    else
                    {
                        if (curStarted)
                            cur += c;
                        i++;
                    }
                    continue;
                }
                if (c == '\'')
                {
                    state = 1;
                    curStarted = true;
                    i++;
                    continue;
                }
                if (c == '"')
                {
                    state = 2;
                    curStarted = true;
                    i++;
                    continue;
                }
                if (c == '\\')
                {
                    if (i + 1 < len)
                    {
                        char next = text[i + 1];
                        if (next == '\n')
                        {
                            i += 2;
                            continue;
                        }
                        cur += next;
                        curStarted = true;
                        i += 2;
                    }
                    else
                    {
                        i++;
                    }
                    continue;
                }
                if (c == '`')
                {
                    unsup = true;
                    int bt = text.IndexOf('`', i + 1);
                    if (bt >= 0)
                        i = bt + 1;
                    else
                        i = len;
                    curStarted = true;
                    continue;
                }
                if (c == '$')
                {
                    ShHandleDollar(text, i, false);
                    i = nextI;
                    continue;
                }
                if (c == '>' || c == '<' || c == '|' || c == '&')
                {
                    unsup = true;
                    i++;
                    continue;
                }
                if (c == '(' || c == ')')
                {
                    unsup = true;
                    i++;
                    continue;
                }
                if (c == '{' || c == '}')
                {
                    unsup = true;
                    cur += c;
                    curStarted = true;
                    i++;
                    continue;
                }
                if (c == '*' || c == '?' || c == '[')
                {
                    unsup = true;
                    cur += c;
                    curStarted = true;
                    i++;
                    continue;
                }
                cur += c;
                curStarted = true;
                i++;
            }
            if (state != 0)
                unsup = true;
            if (splitWs)
            {
                if (curStarted)
                    TokFlush();
            }
            else
            {
                if (curStarted || cur.Length != 0)
                    tokens = new List<string> { cur };
            }
        }

        private static bool StartsWithDollarPhrase(string v, string phrase)
        {
            return v.StartsWith(phrase, StringComparison.Ordinal);
        }

        private static bool EndsWithWhitespaceAndPwd(string v)
        {
            int p = 0;
            int len = v.Length;
            int ws = p;
            while (p < len && (v[p] == ' ' || v[p] == '\t'))
                p++;
            if (p == ws)
                return false;
            if (p + 1 >= len || v[p] != '&' || v[p + 1] != '&')
                return false;
            p += 2;
            ws = p;
            while (p < len && (v[p] == ' ' || v[p] == '\t'))
                p++;
            if (p == ws)
                return false;
            return v.Substring(p) == "pwd)";
        }

        private static bool ShIsScriptDirCanon(string rhs)
        {
            string v = rhs;
            if (v.Length >= 2 && v[0] == '"' && v[v.Length - 1] == '"')
                v = v.Substring(1, v.Length - 2);
            if (!v.StartsWith("$(cd ", StringComparison.Ordinal))
                return false;
            v = v.Substring(5);
            if (v.StartsWith("\"", StringComparison.Ordinal))
                v = v.Substring(1);
            if (!v.StartsWith("$(dirname ", StringComparison.Ordinal))
                return false;
            v = v.Substring(10);
            if (v.StartsWith("\"", StringComparison.Ordinal))
                v = v.Substring(1);
            if (v.StartsWith("${BASH_SOURCE[0]}", StringComparison.Ordinal))
                v = v.Substring(17);
            else if (v.StartsWith("${BASH_SOURCE}", StringComparison.Ordinal))
                v = v.Substring(14);
            else if (v.StartsWith("$BASH_SOURCE", StringComparison.Ordinal))
                v = v.Substring(12);
            else if (v.StartsWith("$0", StringComparison.Ordinal))
                v = v.Substring(2);
            else
                return false;
            if (v.StartsWith("\"", StringComparison.Ordinal))
                v = v.Substring(1);
            if (v.Length == 0 || v[0] != ')')
                return false;
            v = v.Substring(1);
            if (v.StartsWith("\"", StringComparison.Ordinal))
                v = v.Substring(1);
            return EndsWithWhitespaceAndPwd(v);
        }

        private static bool ShIsProjectRootCanon(string rhs)
        {
            string v = rhs;
            if (v.Length >= 2 && v[0] == '"' && v[v.Length - 1] == '"')
                v = v.Substring(1, v.Length - 2);
            if (!v.StartsWith("$(cd ", StringComparison.Ordinal))
                return false;
            v = v.Substring(5);
            if (v.StartsWith("\"", StringComparison.Ordinal))
                v = v.Substring(1);
            if (v.StartsWith("$SCRIPT_DIR", StringComparison.Ordinal))
                v = v.Substring(11);
            else if (v.StartsWith("${SCRIPT_DIR}", StringComparison.Ordinal))
                v = v.Substring(13);
            else
                return false;
            if (!v.StartsWith("/../..", StringComparison.Ordinal))
                return false;
            v = v.Substring(6);
            if (v.StartsWith("\"", StringComparison.Ordinal))
                v = v.Substring(1);
            return EndsWithWhitespaceAndPwd(v);
        }

        private static string ShExtractFirstWord(string cmd)
        {
            int len = cmd.Length;
            int i = 0;
            int state = 0;
            while (i < len)
            {
                char c = cmd[i];
                if (state == 1)
                {
                    if (c == '\'')
                        state = 0;
                    i++;
                    continue;
                }
                if (state == 2)
                {
                    if (c == '\\')
                    {
                        i += 2;
                        continue;
                    }
                    if (c == '"')
                        state = 0;
                    i++;
                    continue;
                }
                if (IsWs(c))
                    break;
                if (c == '\'')
                {
                    state = 1;
                    i++;
                    continue;
                }
                if (c == '"')
                {
                    state = 2;
                    i++;
                    continue;
                }
                if (c == '\\')
                {
                    i += 2;
                    continue;
                }
                i++;
            }
            return cmd.Substring(0, Math.Min(i, len));
        }

        private static bool ShRhsHasCommandTail(string rhs)
        {
            int len = rhs.Length;
            int state = 0;
            int i = 0;
            while (i < len)
            {
                char c = rhs[i];
                if (state == 1)
                {
                    if (c == '\'')
                        state = 0;
                    i++;
                    continue;
                }
                if (state == 2)
                {
                    if (c == '\\')
                    {
                        i += 2;
                        continue;
                    }
                    if (c == '"')
                        state = 0;
                    i++;
                    continue;
                }
                if (c == '\'')
                {
                    state = 1;
                    i++;
                    continue;
                }
                if (c == '"')
                {
                    state = 2;
                    i++;
                    continue;
                }
                if (c == '\\')
                {
                    i += 2;
                    continue;
                }
                if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
                {
                    int j = i + 1;
                    while (j < len &&
                           (rhs[j] == ' ' || rhs[j] == '\t' || rhs[j] == '\n' || rhs[j] == '\r'))
                        j++;
                    return j < len;
                }
                i++;
            }
            return false;
        }

        private void ShProcessCommand(string cmd)
        {
            cmd = TrimWs(cmd);
            if (cmd.Length == 0)
                return;
            int len = cmd.Length;
            char first = cmd[0];
            if (IsIdentStart(first))
            {
                int i = 0;
                while (i < len && IsIdentChar(cmd[i]))
                    i++;
                string name = cmd.Substring(0, i);
                bool plus = i < len && cmd[i] == '+' && i + 1 < len && cmd[i + 1] == '=';
                bool assign = i < len && cmd[i] == '=';
                if (assign || plus)
                {
                    if (plus)
                    {
                        AddRule("build-unsupported-construct");
                        return;
                    }
                    string rhs = cmd.Substring(i + 1);
                    if (name == "IFS")
                    {
                        AddRule("build-unsupported-construct");
                        return;
                    }
                    if (arrayVars.Contains(name) && !rhs.StartsWith("(", StringComparison.Ordinal))
                    {
                        AddRule("build-unsupported-construct");
                        return;
                    }
                    if (name == "SCRIPT_DIR" && ShIsScriptDirCanon(rhs))
                    {
                        scalarVars[name] = Sent + "/tests/" + suite;
                        return;
                    }
                    if (name == "PROJECT_ROOT" && ShIsProjectRootCanon(rhs))
                    {
                        scalarVars[name] = Sent;
                        return;
                    }
                    if (rhs.StartsWith("(", StringComparison.Ordinal))
                    {
                        int depth = 0;
                        int state = 0;
                        int endPos = -1;
                        int ri = 0;
                        while (ri < rhs.Length)
                        {
                            char c = rhs[ri];
                            if (state == 1)
                            {
                                if (c == '\'')
                                    state = 0;
                                ri++;
                                continue;
                            }
                            if (state == 2)
                            {
                                if (c == '\\')
                                {
                                    ri += 2;
                                    continue;
                                }
                                if (c == '"')
                                    state = 0;
                                ri++;
                                continue;
                            }
                            if (c == '\'')
                            {
                                state = 1;
                                ri++;
                                continue;
                            }
                            if (c == '"')
                            {
                                state = 2;
                                ri++;
                                continue;
                            }
                            if (c == '\\')
                            {
                                ri += 2;
                                continue;
                            }
                            if (c == '(')
                                depth++;
                            else if (c == ')')
                            {
                                depth--;
                                if (depth == 0)
                                {
                                    endPos = ri;
                                    break;
                                }
                            }
                            ri++;
                        }
                        if (endPos < 0 || TrimWs(rhs.Substring(endPos + 1)).Length != 0)
                        {
                            AddRule("build-unsupported-construct");
                            return;
                        }
                        string inner = rhs.Substring(1, endPos - 1);
                        unsup = false;
                        ShParseValue(inner, true);
                        if (unsup)
                            AddRule("build-unsupported-construct");
                        arrayVars.Add(name);
                        arrayVals[name] = new List<string>(tokens);
                        return;
                    }
                    if (ShRhsHasCommandTail(rhs))
                    {
                        AddRule("build-unsupported-construct");
                        return;
                    }
                    unsup = false;
                    ShParseValue(rhs, false);
                    if (unsup)
                        AddRule("build-unsupported-construct");
                    string val = tokens.Count > 0 ? string.Join(" ", tokens) : "";
                    scalarVars[name] = val;
                    return;
                }
            }
            string raw = ShExtractFirstWord(cmd);
            if (raw.Length == 0)
                return;
            unsup = false;
            ShParseValue(raw, true);
            if (unsup)
            {
                AddRule("build-unsupported-construct");
                return;
            }
            if (tokens.Count != 1 ||
                tokens[0].IndexOfAny(new char[] { ' ', '\t', '\n', '\r' }) >= 0)
            {
                AddRule("build-unsupported-construct");
                return;
            }
            unsup = false;
            ShParseValue(cmd, true);
            if (unsup)
            {
                AddRule("build-unsupported-construct");
                return;
            }
            if (tokens.Count < 1)
                return;
            if (tokens[0] == "gcc")
            {
                CheckInvocation();
                return;
            }
            string cmdWord = tokens[0].ToLowerInvariant();
            if (!(cmdWord == "echo" || cmdWord == "exit" || cmdWord == "strip" ||
                  cmdWord == "set" || cmdWord == "chmod" || cmdWord == "cd" ||
                  cmdWord == "true" || cmdWord == "false" || cmdWord == ":"))
                AddRule("build-unsupported-construct");
        }

        private string ShSkipHeredocs(string text)
        {
            string[] lines = text.Split('\n');
            string outText = "";
            int i = 0;
            while (i < lines.Length)
            {
                string line = lines[i];
                Match m = Regex.Match(line, "^[ \t]*cat[ \t]+>[ \t]*[^ \t]+[ \t]*<<[ \t]*");
                if (m.Success)
                {
                    string rest = line.Substring(m.Length);
                    rest = rest.TrimEnd(' ', '\t');
                    string delim = "";
                    if (Regex.IsMatch(rest, "^'[^']*'$"))
                        delim = rest.Substring(1, rest.Length - 2);
                    else if (Regex.IsMatch(rest, "^\"[^\"]*\"$"))
                        delim = rest.Substring(1, rest.Length - 2);
                    else if (Regex.IsMatch(rest, "^[^ \\t]+$"))
                        delim = rest;
                    if (delim.Length != 0)
                    {
                        i++;
                        while (i < lines.Length && lines[i] != delim)
                            i++;
                        if (i < lines.Length)
                            i++;
                        else
                            heredocBad = true;
                        continue;
                    }
                }
                if (outText.Length != 0)
                    outText += "\n";
                outText += line;
                i++;
            }
            return outText;
        }

        private string ShStripComments(string text)
        {
            string outText = "";
            int state = 0;
            int len = text.Length;
            int i = 0;
            while (i < len)
            {
                char c = text[i];
                if (state == 1)
                {
                    outText += c;
                    if (c == '\'')
                        state = 0;
                    i++;
                    continue;
                }
                if (state == 2)
                {
                    if (c == '\\')
                    {
                        if (i + 1 < len)
                        {
                            char next = text[i + 1];
                            if (next == '\n')
                            {
                                i += 2;
                                continue;
                            }
                            outText += c;
                            outText += next;
                            i += 2;
                            continue;
                        }
                        outText += c;
                        i++;
                        continue;
                    }
                    outText += c;
                    if (c == '"')
                        state = 0;
                    i++;
                    continue;
                }
                if (c == '#')
                {
                    char prev = i > 0 ? text[i - 1] : '\0';
                    if (i == 0 || prev == ' ' || prev == '\t' || prev == '\n' ||
                        prev == ';' || prev == '|' || prev == '&' || prev == '(' ||
                        prev == ')' || prev == '<' || prev == '>')
                    {
                        while (i < len && text[i] != '\n')
                            i++;
                        continue;
                    }
                }
                if (c == '\'')
                {
                    state = 1;
                    outText += c;
                    i++;
                    continue;
                }
                if (c == '"')
                {
                    state = 2;
                    outText += c;
                    i++;
                    continue;
                }
                if (c == '\\')
                {
                    if (i + 1 < len)
                    {
                        char next = text[i + 1];
                        if (next == '\n')
                        {
                            i += 2;
                            continue;
                        }
                        outText += c;
                        outText += next;
                        i += 2;
                        continue;
                    }
                    outText += c;
                    i++;
                    continue;
                }
                if (c == '<' && i + 1 < len && text[i + 1] == '<')
                    heredocBad = true;
                outText += c;
                i++;
            }
            return outText;
        }

        private static List<string> ShSplitCommands(string text)
        {
            List<string> commands = new List<string>();
            int len = text.Length;
            int i = 0;
            int state = 0;
            int depth = 0;
            string curCmd = "";
            while (i < len)
            {
                char c = text[i];
                if (state == 1)
                {
                    curCmd += c;
                    if (c == '\'')
                        state = 0;
                    i++;
                    continue;
                }
                if (state == 2)
                {
                    curCmd += c;
                    if (c == '\\')
                    {
                        if (i + 1 < len)
                        {
                            curCmd += text[i + 1];
                            i += 2;
                            continue;
                        }
                        i++;
                        continue;
                    }
                    if (c == '"')
                        state = 0;
                    i++;
                    continue;
                }
                if (c == '\'')
                {
                    state = 1;
                    curCmd += c;
                    i++;
                    continue;
                }
                if (c == '"')
                {
                    state = 2;
                    curCmd += c;
                    i++;
                    continue;
                }
                if (c == '\\')
                {
                    curCmd += c;
                    if (i + 1 < len)
                    {
                        curCmd += text[i + 1];
                        i += 2;
                        continue;
                    }
                    i++;
                    continue;
                }
                if (c == '(')
                {
                    depth++;
                    curCmd += c;
                    i++;
                    continue;
                }
                if (c == ')')
                {
                    if (depth > 0)
                        depth--;
                    curCmd += c;
                    i++;
                    continue;
                }
                if (c == '&' && i + 1 < len && text[i + 1] == '&')
                {
                    if (depth == 0)
                    {
                        string cmd = TrimWs(curCmd);
                        if (cmd.Length != 0)
                            commands.Add(cmd);
                        curCmd = "";
                        i += 2;
                        continue;
                    }
                    curCmd += "&&";
                    i += 2;
                    continue;
                }
                if (c == '|' && i + 1 < len && text[i + 1] == '|')
                {
                    if (depth == 0)
                    {
                        string cmd = TrimWs(curCmd);
                        if (cmd.Length != 0)
                            commands.Add(cmd);
                        curCmd = "";
                        i += 2;
                        continue;
                    }
                    curCmd += "||";
                    i += 2;
                    continue;
                }
                if (depth == 0 && (c == '\n' || c == ';'))
                {
                    string cmd = TrimWs(curCmd);
                    if (cmd.Length != 0)
                        commands.Add(cmd);
                    curCmd = "";
                    i++;
                    continue;
                }
                curCmd += c;
                i++;
            }
            string last = TrimWs(curCmd);
            if (last.Length != 0)
                commands.Add(last);
            return commands;
        }

        private static void BatAddCommand(List<string> commands, string line)
        {
            line = TrimWs(line);
            if (line.Length == 0)
                return;
            if (line.StartsWith("::", StringComparison.Ordinal))
                return;
            string first = line.Substring(0, Math.Min(3, line.Length)).ToLowerInvariant();
            if (first == "rem" && (line.Length == 3 || line[3] == ' ' || line[3] == '\t'))
                return;
            int idx = 0;
            while (idx < line.Length && (line[idx] == ' ' || line[idx] == '\t'))
                idx++;
            if (idx < line.Length && line[idx] == '@')
                line = line.Substring(0, idx) + line.Substring(idx + 1);
            line = TrimWs(line);
            if (line.Length == 0)
                return;
            commands.Add(line);
        }

        private static bool BatIsRemLine(string line)
        {
            int len = line.Length;
            int i = 0;
            while (i < len && (line[i] == ' ' || line[i] == '\t'))
                i++;
            if (i < len && line[i] == '@')
                i++;
            if (i + 3 > len)
                return false;
            if (line.Substring(i, 3).ToLowerInvariant() != "rem")
                return false;
            if (i + 3 == len)
                return true;
            char next = line[i + 3];
            return next == ' ' || next == '\t';
        }

        private List<string> BatSplitCommands(string text)
        {
            List<string> commands = new List<string>();
            string[] raw = text.Split('\n');
            string curLine = "";
            bool quote = false;
            foreach (string l in raw)
            {
                string line = l;
                bool cont = false;
                if (BatIsRemLine(line))
                {
                    if (BatBadCaretOrQuote(line))
                        AddRule("build-unsupported-construct");
                }
                else if (line.Length > 0)
                {
                    for (int k = 0; k < line.Length - 1; k++)
                    {
                        if (line[k] == '"')
                            quote = !quote;
                    }
                    char last = line[line.Length - 1];
                    if (last == '^' && !quote)
                    {
                        cont = true;
                        line = line.Substring(0, line.Length - 1);
                        if (BatBadCaretOrQuote(line))
                            AddRule("build-unsupported-construct");
                    }
                    else
                    {
                        if (last == '"')
                            quote = !quote;
                        if (BatBadCaretOrQuote(line))
                            AddRule("build-unsupported-construct");
                    }
                }
                curLine += line;
                if (!cont)
                {
                    BatAddCommand(commands, curLine);
                    curLine = "";
                    quote = false;
                }
            }
            if (curLine.Length != 0)
                BatAddCommand(commands, curLine);
            return commands;
        }

        private string BatExpandString(string text)
        {
            int len = text.Length;
            int i = 0;
            bool quote = false;
            string val = "";
            while (i < len)
            {
                char c = text[i];
                if (c == '"')
                {
                    quote = !quote;
                    val += c;
                    i++;
                    continue;
                }
                if (c == '^')
                {
                    if (!quote)
                        unsup = true;
                    val += c;
                    i++;
                    continue;
                }
                if (c == '!')
                {
                    unsup = true;
                    val += c;
                    i++;
                    continue;
                }
                if (c == '>' || c == '<' || c == '|' || c == '&' ||
                    c == '(' || c == ')')
                {
                    if (!quote)
                        unsup = true;
                    val += c;
                    i++;
                    continue;
                }
                if (c == '%')
                {
                    if (i + 5 <= len && text.Substring(i, 5).ToLowerInvariant() == "%~dp0")
                    {
                        val += Sent + "/tests/" + suite + "/";
                        i += 5;
                        continue;
                    }
                    if (i + 2 <= len && text[i + 1] == '~')
                    {
                        unsup = true;
                        val += c;
                        i++;
                        continue;
                    }
                    int next = text.IndexOf('%', i + 1);
                    if (next < 0)
                    {
                        unsup = true;
                        val += c;
                        i++;
                        continue;
                    }
                    string name = text.Substring(i + 1, next - i - 1);
                    i = next + 1;
                    if (name.Length == 0)
                    {
                        unsup = true;
                        continue;
                    }
                    string lname = name.ToLowerInvariant();
                    if (scalarVars.TryGetValue(lname, out string stored))
                    {
                        val += stored;
                    }
                    else if (lname == "script_dir")
                    {
                        val += Sent + "/tests/" + suite + "/";
                    }
                    else if (lname == "project_root" || lname == "root")
                    {
                        val += Sent;
                    }
                    else
                    {
                        unsup = true;
                    }
                    continue;
                }
                val += c;
                i++;
            }
            if (quote)
                unsup = true;
            return val;
        }

        private static string BatExtractFirstWord(string cmd)
        {
            int len = cmd.Length;
            int i = 0;
            bool quote = false;
            while (i < len)
            {
                char c = cmd[i];
                if (c == '"')
                {
                    quote = !quote;
                    i++;
                    continue;
                }
                if (!quote && IsWs(c))
                    break;
                i++;
            }
            return cmd.Substring(0, Math.Min(i, len));
        }

        private void BatTokenize(string text)
        {
            TokReset();
            int len = text.Length;
            int i = 0;
            bool quote = false;
            while (i < len)
            {
                char c = text[i];
                if (c == '"')
                {
                    quote = !quote;
                    curStarted = true;
                    i++;
                    continue;
                }
                if (!quote && IsWs(c))
                {
                    if (curStarted)
                        TokFlush();
                    i++;
                    continue;
                }
                if (!quote && (c == '>' || c == '<' || c == '|' || c == '&' ||
                               c == '(' || c == ')'))
                {
                    unsup = true;
                    if (curStarted)
                        TokFlush();
                    i++;
                    continue;
                }
                cur += c;
                curStarted = true;
                i++;
            }
            if (quote)
                unsup = true;
            if (curStarted)
                TokFlush();
        }

        private static bool BatHasForbiddenWord(string t)
        {
            return Regex.IsMatch(t, "(^|[^a-z0-9_])(gcc|call|eval|cmd|powershell|pwsh|start|sh|bash|wsl)([^a-z0-9_]|$)");
        }

        private static bool BatBadCaretOrQuote(string text)
        {
            bool quote = false;
            bool caret = false;
            foreach (char c in text)
            {
                if (c == '"')
                    quote = !quote;
                else if (c == '^' && !quote)
                    caret = true;
            }
            return caret;
        }

        private static bool BatHasUnquotedMeta(string text)
        {
            bool quote = false;
            foreach (char c in text)
            {
                if (c == '"')
                {
                    quote = !quote;
                    continue;
                }
                if (!quote && (c == '&' || c == '|' || c == '>' || c == '<' ||
                               c == '(' || c == ')'))
                    return true;
            }
            return false;
        }

        private static bool BatCheckIf(string cmd)
        {
            int len = cmd.Length;
            bool quote = false;
            int lp = -1;
            int oc = 0;
            int cc = 0;
            bool bad = false;
            for (int i = 0; i < len; i++)
            {
                char c = cmd[i];
                if (c == '"')
                {
                    quote = !quote;
                    continue;
                }
                if (quote)
                    continue;
                if (c == '(')
                {
                    oc++;
                    if (lp < 0)
                        lp = i;
                }
                else if (c == ')')
                {
                    cc++;
                }
                else if (c == '&' || c == '|' || c == '<' || c == '>')
                {
                    bad = true;
                }
            }
            if (bad)
                return false;
            if (oc == 0 && cc == 0)
            {
                string tl = cmd.ToLowerInvariant();
                if (Regex.IsMatch(tl, @"^if[ \t]+%errorlevel%[ \t]+(equ|neq|lss|leq|gtr|geq)[ \t]+[0-9]+[ \t]+exit[ \t]+/b[ \t]+[0-9]+[ \t]*$"))
                    return true;
                if (Regex.IsMatch(tl, @"^if[ \t]+%errorlevel%[ \t]+(equ|neq|lss|leq|gtr|geq)[ \t]+[0-9]+[ \t]+echo[ \t]+[^%&|<>()^""]+$"))
                    return true;
                if (Regex.IsMatch(tl, @"^if[ \t]+[^%&|<>()^""!]+[ \t]+(echo[ \t]+[^%&|<>()^""]+|exit[ \t]+/b[ \t]+[0-9]+)[ \t]*$"))
                    return true;
                return false;
            }
            if (oc == 1 && cc == 0)
            {
                if (TrimWs(cmd.Substring(lp + 1)).Length != 0)
                    return false;
                string cond = cmd.Substring(0, lp);
                if (BatHasForbiddenWord(cond.ToLowerInvariant()))
                    return false;
                return true;
            }
            return false;
        }

        private void BatProcessCommand(string cmd)
        {
            cmd = TrimWs(cmd);
            if (cmd.Length == 0)
                return;
            if (BatBadCaretOrQuote(cmd))
            {
                AddRule("build-unsupported-construct");
                return;
            }
            if (cmd[0] == '@')
            {
                AddRule("build-unsupported-construct");
                return;
            }
            string firstRaw = BatExtractFirstWord(cmd);
            string firstWord = TrimWs(firstRaw).ToLowerInvariant();
            if (firstWord == "if")
            {
                if (!BatCheckIf(cmd))
                    AddRule("build-unsupported-construct");
                return;
            }
            if (cmd == ")")
                return;
            if (firstWord == "set")
            {
                if (BatHasUnquotedMeta(cmd))
                {
                    AddRule("build-unsupported-construct");
                    return;
                }
                string rest = cmd;
                int p = 0;
                while (p < rest.Length && (rest[p] == ' ' || rest[p] == '\t'))
                    p++;
                rest = rest.Substring(p);
                if (rest.Length < 3 ||
                    rest.Substring(0, 3).ToLowerInvariant() != "set" ||
                    (rest.Length > 3 && rest[3] != ' ' && rest[3] != '\t'))
                {
                    AddRule("build-unsupported-construct");
                    return;
                }
                rest = rest.Substring(3);
                while (rest.Length > 0 && (rest[0] == ' ' || rest[0] == '\t'))
                    rest = rest.Substring(1);
                int eq = rest.IndexOf('=');
                if (eq < 1)
                {
                    AddRule("build-unsupported-construct");
                    return;
                }
                string left = rest.Substring(0, eq);
                if (!Regex.IsMatch(left, "^[A-Za-z_][A-Za-z0-9_]*$"))
                {
                    AddRule("build-unsupported-construct");
                    return;
                }
                left = left.ToLowerInvariant();
                string value = rest.Substring(eq + 1);
                if (value.IndexOf('"') >= 0 || value.IndexOf('^') >= 0)
                {
                    AddRule("build-unsupported-construct");
                    return;
                }
                unsup = false;
                string expanded = BatExpandString(value);
                if (unsup)
                {
                    AddRule("build-unsupported-construct");
                    return;
                }
                scalarVars[left] = expanded;
                return;
            }
            if (firstWord == "echo" || firstWord == "exit" || firstWord == "strip" ||
                firstWord == "setlocal" || firstWord == "chmod" || firstWord == "cd" ||
                firstWord == "true" || firstWord == "false" ||
                firstWord == "nm" || firstWord == "findstr")
            {
                if (BatHasUnquotedMeta(cmd))
                    AddRule("build-unsupported-construct");
                return;
            }
            unsup = false;
            string firstExpanded = BatExpandString(firstRaw);
            if (unsup)
            {
                AddRule("build-unsupported-construct");
                return;
            }
            firstExpanded = firstExpanded.Replace("\"", "");
            firstExpanded = TrimWs(firstExpanded);
            if (firstExpanded.IndexOfAny(new char[] { ' ', '\t', '\n', '\r' }) >= 0)
            {
                AddRule("build-unsupported-construct");
                return;
            }
            if (firstExpanded.ToLowerInvariant() != "gcc")
            {
                AddRule("build-unsupported-construct");
                return;
            }
            unsup = false;
            string whole = BatExpandString(cmd);
            if (unsup)
            {
                AddRule("build-unsupported-construct");
                return;
            }
            BatTokenize(whole);
            if (unsup)
            {
                AddRule("build-unsupported-construct");
                return;
            }
            CheckInvocation();
        }

        private bool HasToken(string tok)
        {
            foreach (string t in tokens)
            {
                if (t == tok)
                    return true;
            }
            return false;
        }

        private void CheckInvocation()
        {
            Rules rules = ctx.Rules;
            bool isC = false;
            for (int k = 0; k < tokens.Count; k++)
            {
                if (tokens[k] == "-c")
                    isC = true;
            }
            if (!string.IsNullOrEmpty(rules.CompileRequiredFlag) && !HasToken(rules.CompileRequiredFlag))
                AddRule("build-missing-ffreestanding");
            if (!string.IsNullOrEmpty(rules.CompileRequiredOptimizationFlag))
            {
                int optCount = 0;
                string optTok = "";
                for (int k = 0; k < tokens.Count; k++)
                {
                    string tok = tokens[k];
                    if (tok.StartsWith("-O", StringComparison.Ordinal))
                    {
                        optCount++;
                        optTok = tok;
                    }
                }
                if (optCount != 1 || optTok != rules.CompileRequiredOptimizationFlag)
                    AddRule("build-missing-os");
            }
            if (!string.IsNullOrEmpty(rules.CompileRequiredNoBuiltinFlag) &&
                !HasToken(rules.CompileRequiredNoBuiltinFlag))
                AddRule("build-missing-no-builtin");
            if (!string.IsNullOrEmpty(rules.CompileRequiredNoTreeLoopDistributePatternsFlag) &&
                !HasToken(rules.CompileRequiredNoTreeLoopDistributePatternsFlag))
                AddRule("build-missing-no-tree-loop-distribute-patterns");
            string reqStartup = null;
            if (!isC)
            {
                if (!string.IsNullOrEmpty(rules.LinkRequiredFlag) && !HasToken(rules.LinkRequiredFlag))
                    AddRule("build-missing-nostdlib");
                reqStartup = kind == "bat" ? rules.LinkRequiredStartupWindows : rules.LinkRequiredStartupLinux;
            }
            string[] norm = new string[tokens.Count];
            for (int k = 0; k < tokens.Count; k++)
                norm[k] = NormPath(tokens[k], suite);
            if (!isC)
            {
                if (!string.IsNullOrEmpty(reqStartup))
                {
                    bool found = false;
                    for (int k = 0; k < tokens.Count; k++)
                    {
                        if (norm[k] == reqStartup)
                            found = true;
                    }
                    if (!found)
                        AddRule("build-missing-startup-source");
                }
                if (kind == "sh")
                {
                    if (!string.IsNullOrEmpty(rules.LinkRequiredEnvLinux))
                    {
                        bool found = false;
                        for (int k = 0; k < tokens.Count; k++)
                        {
                            if (norm[k] == rules.LinkRequiredEnvLinux)
                                found = true;
                        }
                        if (!found)
                            AddRule("build-missing-env-source");
                    }
                }
                else
                {
                    string console = rules.LinkRequiredFlagWindows;
                    if (!string.IsNullOrEmpty(console) && !HasToken(console))
                        AddRule("build-missing-console-subsystem");
                }
            }
            for (int k = 0; k < tokens.Count; k++)
            {
                if (tokens[k].StartsWith("@", StringComparison.Ordinal))
                    AddRule("build-unsupported-construct");
            }
            for (int k = 0; k < tokens.Count; k++)
            {
                if (rules.BuildForbiddenFlag.Contains(tokens[k]))
                    AddRule("build-forbidden-flag");
            }
            for (int k = 0; k < tokens.Count; k++)
            {
                string tok = tokens[k];
                string name = null;
                if (tok.StartsWith("-l", StringComparison.Ordinal) && tok.Length > 2)
                {
                    name = tok.Substring(2);
                }
                else if (tok == "-l" && k + 1 < tokens.Count)
                {
                    name = tokens[k + 1];
                    k++;
                }
                if (!string.IsNullOrEmpty(name))
                {
                    if (kind == "sh")
                        AddRule("build-forbidden-import-lib");
                    else if (!rules.BuildAllowedImportLib.Contains(name))
                        AddRule("build-forbidden-import-lib");
                }
            }
            for (int k = 0; k < tokens.Count; k++)
            {
                string tok = tokens[k];
                string path = null;
                if (tok.StartsWith("-I", StringComparison.Ordinal) && tok.Length > 2)
                    path = tok.Substring(2);
                else if (tok == "-I" && k + 1 < tokens.Count)
                    path = tokens[k + 1];
                else if (tok.StartsWith("/I", StringComparison.Ordinal) && tok.Length > 2)
                    path = tok.Substring(2);
                else if (tok == "/I" && k + 1 < tokens.Count)
                    path = tokens[k + 1];
                if (!string.IsNullOrEmpty(path))
                {
                    string normPath = NormPath(path, suite);
                    if (!string.IsNullOrEmpty(normPath))
                        AddSuiteDir(normPath);
                }
            }
        }

        public void Run(string text)
        {
            text = text.Replace("\r\n", "\n").Replace("\r", "\n");
            if (kind == "sh")
            {
                text = ShSkipHeredocs(text);
                text = ShStripComments(text);
                if (heredocBad)
                    AddRule("build-unsupported-construct");
                List<string> commands = ShSplitCommands(text);
                foreach (string cmd in commands)
                    ShProcessCommand(cmd);
            }
            else
            {
                List<string> commands = BatSplitCommands(text);
                foreach (string cmd in commands)
                    BatProcessCommand(cmd);
            }
        }
    }

    private static void CopyTree(string source, string destination)
    {
        Directory.CreateDirectory(destination);
        foreach (string dir in Directory.EnumerateDirectories(source, "*", SearchOption.AllDirectories))
        {
            string rel = Path.GetRelativePath(source, dir);
            Directory.CreateDirectory(Path.Combine(destination, rel));
        }
        foreach (string file in Directory.EnumerateFiles(source, "*", SearchOption.AllDirectories))
        {
            string rel = Path.GetRelativePath(source, file);
            string dir = Path.GetDirectoryName(rel);
            string name = Path.GetFileName(rel);
            if (name.EndsWith(".fixture", StringComparison.Ordinal))
                name = name.Substring(0, name.Length - ".fixture".Length);
            string targetDir = string.IsNullOrEmpty(dir) ? destination : Path.Combine(destination, dir);
            Directory.CreateDirectory(targetDir);
            File.Copy(file, Path.Combine(targetDir, name), true);
        }
    }

    private static int RunParity(Rules rules, string rulesPath, string parityDir)
    {
        string manifestPath = Path.Combine(parityDir, "manifest.tsv");
        if (!File.Exists(manifestPath))
        {
            Console.Error.WriteLine("Parity manifest not found: " + manifestPath);
            return 2;
        }
        string[] lines = Encoding.Latin1.GetString(File.ReadAllBytes(manifestPath)).Replace("\r\n", "\n").Replace("\r", "\n").Split('\n');
        int caseCount = 0;
        int mismatches = 0;
        foreach (string rawLine in lines)
        {
            if (rawLine.Length == 0 || rawLine.StartsWith("#", StringComparison.Ordinal))
                continue;
            string[] cols = rawLine.Split('\t');
            if (cols.Length != 3 || cols[0].Length == 0 || cols[1].Length == 0 || cols[2].Length == 0)
            {
                Console.Error.WriteLine("Malformed parity manifest line: " + rawLine);
                return 2;
            }
            caseCount++;
            string caseId = cols[0];
            string expectedExit = cols[1];
            string expectedFindings = cols[2];
            string caseSrc = Path.Combine(parityDir, "cases", caseId.Replace('/', Path.DirectorySeparatorChar));
            if (!Directory.Exists(caseSrc))
            {
                Console.Error.WriteLine("Parity case directory missing: " + caseId);
                return 2;
            }
            string tempRoot = Path.Combine(Path.GetTempPath(), "fundamental-policy-parity-" + Guid.NewGuid().ToString("N"));
            try
            {
                CopyTree(caseSrc, tempRoot);
                ScanResult actual = Scan(tempRoot, rules);
                int actualExit = (actual.Audited == 0 || actual.Findings.Count > 0) ? 1 : 0;
                string actualFindings = actual.Audited == 0
                    ? "EMPTY_SCAN"
                    : (actual.Findings.Count > 0 ? string.Join(";", actual.Findings) : "-");
                if (expectedExit != actualExit.ToString() || expectedFindings != actualFindings)
                {
                    Console.WriteLine("PARITY MISMATCH " + caseId + ": expected_exit=" + expectedExit +
                        " actual_exit=" + actualExit + " expected_findings=" + expectedFindings +
                        " actual_findings=" + actualFindings);
                    mismatches++;
                }
            }
            finally
            {
                try { if (Directory.Exists(tempRoot)) Directory.Delete(tempRoot, true); } catch (Exception) { }
            }
        }
        if (mismatches > 0)
            return 1;
        Console.WriteLine("Policy parity check passed (" + caseCount + " cases)");
        return 0;
    }
}
'@

if (-not ('PolicyGate' -as [type])) {
    Add-Type -TypeDefinition $gateSource -Language CSharp
}

$exitCode = [PolicyGate]::Execute($rootPath, $rulesPath, $parityMode, $parityPath)
exit $exitCode
