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
        public HashSet<string> ExemptFile = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> BannedCHeader = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> AllowedStdHeader = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> SharedForbiddenHeader = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> PlatformMacro = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> ForbiddenCall = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> ForbiddenObject = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> SharedForbiddenObject = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> SharedForbiddenSymbol = new HashSet<string>(StringComparer.Ordinal);
        public HashSet<string> SeamAllowedCall = new HashSet<string>(StringComparer.Ordinal);
    }

    private sealed class ScanResult
    {
        public int Audited;
        public List<string> Findings = new List<string>();
    }

    private static readonly HashSet<string> KnownKeys = new HashSet<string>(StringComparer.Ordinal)
    {
        "exempt_file", "banned_c_header", "allowed_std_header",
        "shared_forbidden_header", "platform_macro", "forbidden_call",
        "forbidden_object", "shared_forbidden_object", "shared_forbidden_symbol",
        "seam_allowed_call"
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
            if (val.Length == 0)
                continue;
            switch (key)
            {
                case "exempt_file": rules.ExemptFile.Add(val); break;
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
        Console.WriteLine("Test source policy check passed (" + result.Audited + " files audited)");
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

    private static ScanResult Scan(string root, Rules rules)
    {
        ScanContext ctx = BuildContext(root, rules);
        foreach (string rel in ctx.Scanned)
        {
            if (rules.ExemptFile.Contains(rel))
                continue;
            string baseName = rel.Substring(rel.LastIndexOf('/') + 1);
            bool seam = baseName.Contains("_linux", StringComparison.Ordinal) ||
                        baseName.Contains("_windows", StringComparison.Ordinal);
            ScanResultHolder.Audited++;
            ProcessFile(ctx, root, rel, seam);
        }
        ScanResult result = new ScanResult { Audited = ScanResultHolder.Audited };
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
                string actualFindings = actual.Findings.Count > 0
                    ? string.Join(";", actual.Findings)
                    : (actual.Audited == 0 ? "EMPTY_SCAN" : "-");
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
