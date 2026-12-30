#!/usr/bin/env bash
#
# Test-source policy gate (POSIX shell / WSL / Git Bash).
# The canonical rule data lives in scripts/test-stdlib-policy.txt.

set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEFAULT_RULES="$SCRIPT_DIR/scripts/test-stdlib-policy.txt"
DEFAULT_PARITY="$SCRIPT_DIR/scripts/test-stdlib-policy-cases"

usage() {
    echo "Usage: $0 [--root <dir>] [--rules <file>] [--parity [<cases-dir>]]" >&2
}

ROOT=""
RULES=""
PARITY=""
PARITY_MODE=0

while [ $# -gt 0 ]; do
    case "$1" in
        --root)
            [ $# -ge 2 ] || { usage; exit 2; }
            ROOT="$2"
            shift 2
            ;;
        --root=*)
            ROOT="${1#--root=}"
            shift
            ;;
        --rules)
            [ $# -ge 2 ] || { usage; exit 2; }
            RULES="$2"
            shift 2
            ;;
        --rules=*)
            RULES="${1#--rules=}"
            shift
            ;;
        --parity)
            PARITY_MODE=1
            if [ $# -ge 2 ]; then
                case "$2" in
                    "")
                        PARITY=""
                        shift 2
                        ;;
                    --*)
                        PARITY=""
                        shift
                        ;;
                    *)
                        PARITY="$2"
                        shift 2
                        ;;
                esac
            else
                PARITY=""
                shift
            fi
            ;;
        --parity=*)
            PARITY="${1#--parity=}"
            PARITY_MODE=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            usage
            exit 2
            ;;
    esac
done

if [ -z "$ROOT" ]; then
    ROOT="$SCRIPT_DIR"
else
    if [ ! -d "$ROOT" ]; then
        echo "Scan root not found: $ROOT" >&2
        exit 2
    fi
    ROOT="$(realpath "$ROOT")"
fi

if [ "$PARITY_MODE" -eq 1 ]; then
    RULES="$DEFAULT_RULES"
    if [ ! -f "$RULES" ]; then
        echo "Rules file not found: $RULES" >&2
        exit 2
    fi
    RULES="$(realpath "$RULES")"
elif [ -z "$RULES" ]; then
    RULES="$DEFAULT_RULES"
else
    if [ ! -f "$RULES" ]; then
        echo "Rules file not found: $RULES" >&2
        exit 2
    fi
    RULES="$(realpath "$RULES")"
fi

if [ "$PARITY_MODE" -eq 1 ]; then
    if [ -z "$PARITY" ]; then
        PARITY="$DEFAULT_PARITY"
    fi
    if [ ! -d "$PARITY" ]; then
        echo "Parity cases directory not found: $PARITY" >&2
        exit 2
    fi
    PARITY="$(realpath "$PARITY")"
fi

WORK="$(mktemp -d)" || {
    echo "Cannot create temporary directory" >&2
    exit 2
}
cleanup() {
    if [ -n "${WORK:-}" ] && [ -d "$WORK" ]; then
        rm -rf "$WORK"
    fi
}
trap cleanup EXIT
trap 'cleanup; exit 130' INT
trap 'cleanup; exit 143' TERM

cat > "$WORK/scan.awk" <<'AWK'
BEGIN {
    FS = "\t"
    root = ENVIRON["POLICY_ROOT"]
    rules_path = ENVIRON["POLICY_RULES"]
    meta_path = ENVIRON["POLICY_META"]
    sub(/\/+$/, "", root)
    BP_SENT = "\001ROOT\001"
    hosted_entry_point = "main"

    split("hosted_entry_point build_compile_required_flag build_compile_required_optimization_flag build_compile_required_no_builtin_flag build_compile_required_no_tree_loop_distribute_patterns_flag build_link_required_flag build_link_required_flag_windows build_link_required_startup_source_windows build_link_required_startup_source_linux build_link_required_env_source_linux banned_c_header allowed_std_header shared_forbidden_header platform_macro forbidden_call forbidden_object shared_forbidden_object shared_forbidden_symbol seam_allowed_call build_allowed_import_lib build_forbidden_flag", known_keys, " ")
    for (i in known_keys)
        known[known_keys[i]] = 1

    if (!read_rules(rules_path))
        exit 2
    if (!read_meta(meta_path))
        exit 2

    for (b = 1; b <= build_script_count; b++)
        scan_build_script(build_scripts[b])

    audited = 0
    for (idx = 1; idx <= scanned_count; idx++) {
        rel = scanned[idx]
        base = rel
        sub(/^.*\//, "", base)
        seam = (index(base, "_linux") > 0 || index(base, "_windows") > 0)
        audited++
        process_file(rel, seam)
    }

    nfind = 0
    delete fp
    delete fr
    for (key in all_findings) {
        sep = index(key, "\t")
        p = substr(key, 1, sep - 1)
        r = substr(key, sep + 1)
        nfind++
        fp[nfind] = p
        fr[nfind] = r
    }
    # insertion sort by path then rule, byte-wise (LC_ALL=C)
    for (i = 2; i <= nfind; i++) {
        kp = fp[i]
        kr = fr[i]
        j = i - 1
        while (j >= 1 && (fp[j] > kp || (fp[j] == kp && fr[j] > kr))) {
            fp[j + 1] = fp[j]
            fr[j + 1] = fr[j]
            j--
        }
        fp[j + 1] = kp
        fr[j + 1] = kr
    }

    if (audited == 0) {
        print "No suite-built test source found to audit"
        exit 1
    }
    if (nfind > 0) {
        for (i = 1; i <= nfind; i++)
            print fp[i] ":" fr[i]
        exit 1
    }
    print "Test source policy check passed (" audited " files audited, " build_script_count " build scripts audited)"
    exit 0
}

function trim(s) {
    sub(/^[ \t\r\v\f]+/, "", s)
    sub(/[ \t\r\v\f]+$/, "", s)
    return s
}

function is_single_key(k) {
    return (k == "hosted_entry_point" ||
            k == "build_compile_required_flag" ||
            k == "build_compile_required_optimization_flag" ||
            k == "build_compile_required_no_builtin_flag" ||
            k == "build_compile_required_no_tree_loop_distribute_patterns_flag" ||
            k == "build_link_required_flag" ||
            k == "build_link_required_flag_windows" ||
            k == "build_link_required_startup_source_windows" ||
            k == "build_link_required_startup_source_linux" ||
            k == "build_link_required_env_source_linux")
}

function read_rules(path,    line, key, val, eq, n, f, rc, seen_single) {
    if (!rules_loaded) {
        rules_loaded = 1
        rc = (getline line < path)
        if (rc < 0) {
            print "Cannot read rules file: " path > "/dev/stderr"
            return 0
        }
        while (rc > 0) {
            sub(/\r$/, "", line)
            line = trim(line)
            if (line != "" && substr(line, 1, 1) != "#") {
                eq = index(line, "=")
                if (eq == 0) {
                    print "Malformed rule line: " line > "/dev/stderr"
                    close(path)
                    return 0
                }
                key = trim(substr(line, 1, eq - 1))
                val = trim(substr(line, eq + 1))
                if (!(key in known)) {
                    print "Unknown rule key: " key > "/dev/stderr"
                    close(path)
                    return 0
                }
                if (is_single_key(key)) {
                    if (key in seen_single) {
                        print "Duplicate single-valued rule key: " key > "/dev/stderr"
                        close(path)
                        return 0
                    }
                    seen_single[key] = 1
                }
                if (val != "") {
                    if (key == "hosted_entry_point") hosted_entry_point = val
                    else if (key == "build_compile_required_flag") bp_compile_flag = val
                    else if (key == "build_compile_required_optimization_flag") bp_opt_flag = val
                    else if (key == "build_compile_required_no_builtin_flag") bp_no_builtin_flag = val
                    else if (key == "build_compile_required_no_tree_loop_distribute_patterns_flag") bp_no_loop_flag = val
                    else if (key == "build_link_required_flag") bp_link_flag = val
                    else if (key == "build_link_required_flag_windows") bp_link_flag_win = val
                    else if (key == "build_link_required_startup_source_windows") bp_startup_win = val
                    else if (key == "build_link_required_startup_source_linux") bp_startup_linux = val
                    else if (key == "build_link_required_env_source_linux") bp_env_linux = val
                    else if (key == "build_allowed_import_lib") build_allowed_import_lib[val] = 1
                    else if (key == "build_forbidden_flag") build_forbidden_flag[val] = 1
                    else if (key == "banned_c_header") banned_c_header[val] = 1
                    else if (key == "allowed_std_header") allowed_std_header[val] = 1
                    else if (key == "shared_forbidden_header") shared_forbidden_header[tolower(val)] = 1
                    else if (key == "platform_macro") platform_macro[val] = 1
                    else if (key == "forbidden_call") forbidden_call[val] = 1
                    else if (key == "forbidden_object") forbidden_object[val] = 1
                    else if (key == "shared_forbidden_object") shared_forbidden_object[val] = 1
                    else if (key == "shared_forbidden_symbol") shared_forbidden_symbol[val] = 1
                    else if (key == "seam_allowed_call") seam_allowed_call[val] = 1
                }
            }
            rc = (getline line < path)
        }
        close(path)
    }
    return 1
}

function read_meta(path,    line, kind, rel, rc, base) {
    rc = (getline line < path)
    if (rc < 0) {
        print "Cannot read metadata: " path > "/dev/stderr"
        return 0
    }
    while (rc > 0) {
        if (line ~ /\t/) {
            kind = substr(line, 1, 1)
            rel = substr(line, 3)
            if (kind == "F") {
                file_exists[rel] = 1
                if (rel ~ /^arch\//) {
                    base = rel
                    sub(/^.*\//, "", base)
                    lower = tolower(base)
                    if (lower ~ /\.h$/) {
                        sub(/^.*\//, "", lower)
                        arch_basename[lower] = 1
                    }
                }
                if (rel ~ /^tests\/[^\/]+\/build-[^\/]*-amd64[^\/]*\.(sh|bat)$/)
                    build_scripts[++build_script_count] = rel
            } else if (kind == "S") {
                base = rel
                sub(/^.*\//, "", base)
                if (base ~ /\.(c|h)$/)
                    scanned[++scanned_count] = rel
            }
        }
        rc = (getline line < path)
    }
    close(path)
    # sort build scripts ordinal
    for (i = 2; i <= build_script_count; i++) {
        k = build_scripts[i]
        j = i - 1
        while (j >= 1 && build_scripts[j] > k) {
            build_scripts[j + 1] = build_scripts[j]
            j--
        }
        build_scripts[j + 1] = k
    }
    return 1
}

function add_finding(rule) {
    file_rules[rule] = 1
}

function finish_file(rel,    r) {
    for (r in file_rules) {
        all_findings[rel "\t" r] = 1
    }
}

function read_whole_file(path,    save_rs, rc, line, text) {
    save_rs = RS
    RS = "\0"
    rc = (getline line < path)
    if (rc < 0) {
        RS = save_rs
        close(path)
        return ""
    }
    text = line
    while ((rc = (getline line < path)) > 0)
        text = text "\0" line
    close(path)
    RS = save_rs
    return text
}

function process_file(rel, seam,    path, text, base, dir, suite, parts, pc, p, i, rc, line) {
    path = root "/" rel
    text = read_whole_file(path)
    if (text == "")
        return

    gsub(/\r\n/, "\n", text)
    gsub(/\r/, "\n", text)
    gsub(/\\\n/, "", text)

    base = rel
    sub(/^.*\//, "", base)
    dir = rel
    if (index(dir, "/") > 0) {
        sub(/\/[^\/]*$/, "", dir)
    } else {
        dir = ""
    }
    suite = ""
    if (dir ~ /^tests\/[^\/]+$/) {
        suite = dir
        sub(/^tests\//, "", suite)
    } else if (dir ~ /^tests\/[^\/]+\//) {
        suite = dir
        sub(/^tests\//, "", suite)
        sub(/\/.*$/, "", suite)
    }
    delete file_rules
    scan_text(text, seam, dir, suite)
    finish_file(rel)
}

function is_ident_start(c) {
    return (c ~ /^[A-Za-z_]$/)
}
function is_ident_char(c) {
    return (c ~ /^[A-Za-z0-9_]$/)
}
function is_ws(c) {
    return (c == " " || c == "\t" || c == "\n" || c == "\r" || c == "\f" || c == "\v")
}

function skip_string(text, pos, len, quote,    i, c) {
    i = pos + 1
    while (i <= len) {
        c = substr(text, i, 1)
        if (c == "\\") {
            i += 2
            continue
        }
        if (c == quote) {
            i++
            return i
        }
        i++
    }
    return i
}

function skip_line_comment(text, pos, len,    i, c) {
    i = pos + 2
    while (i <= len) {
        c = substr(text, i, 1)
        if (c == "\n")
            return i
        i++
    }
    return i
}

function skip_block_comment(text, pos, len,    i, c) {
    i = pos + 2
    while (i <= len) {
        c = substr(text, i, 1)
        if (c == "*" && substr(text, i + 1, 1) == "/")
            return i + 2
        i++
    }
    return i
}

function lookahead_call(text, pos, len,    k, c, nextc) {
    k = pos
    while (k <= len) {
        c = substr(text, k, 1)
        if (is_ws(c)) {
            k++
            continue
        }
        if (c == "/" && substr(text, k + 1, 1) == "/") {
            k = skip_line_comment(text, k, len)
            continue
        }
        if (c == "/" && substr(text, k + 1, 1) == "*") {
            k = skip_block_comment(text, k, len)
            continue
        }
        if (c == "\"" || c == "'") {
            k = skip_string(text, k, len, c)
            continue
        }
        return (c == "(") ? 1 : 0
    }
    return 0
}

function line_has_platform_macro(rest,    i, len, c, name, j) {
    len = length(rest)
    i = 1
    while (i <= len) {
        c = substr(rest, i, 1)
        if (c == "\"") {
            i = skip_string(rest, i, len, "\"")
            continue
        }
        if (c == "'") {
            i = skip_string(rest, i, len, "'")
            continue
        }
        if (c == "/" && substr(rest, i + 1, 1) == "/")
            return 0
        if (c == "/" && substr(rest, i + 1, 1) == "*") {
            i = skip_block_comment(rest, i, len)
            continue
        }
        if (is_ident_start(c)) {
            j = i + 1
            while (j <= len && is_ident_char(substr(rest, j, 1)))
                j++
            name = substr(rest, i, j - i)
            if (name in platform_macro)
                return 1
            i = j
            continue
        }
        i++
    }
    return 0
}

function parse_directive(text, pos, len, seam,    e, nl, line, rest, i, L, c, kw, kwstart, kwend, raw, form, close_idx, tmp) {
    nl = index(substr(text, pos), "\n")
    if (nl == 0)
        e = len
    else
        e = pos + nl - 2
    line = substr(text, pos, e - pos + 1)
    i = 2
    L = length(line)
    while (i <= L && (substr(line, i, 1) == " " || substr(line, i, 1) == "\t"))
        i++
    kwstart = i
    while (i <= L && is_ident_char(substr(line, i, 1)))
        i++
    kwend = i - 1
    if (kwend < kwstart)
        return
    kw = substr(line, kwstart, kwend - kwstart + 1)
    if (kw == "include") {
        while (i <= L && (substr(line, i, 1) == " " || substr(line, i, 1) == "\t"))
            i++
        if (i <= L) {
            c = substr(line, i, 1)
            if (c == "<" || c == "\"") {
                form = c
                close_idx = index(substr(line, i + 1), (c == "<") ? ">" : "\"")
                if (close_idx != 0) {
                    raw = substr(line, i + 1, close_idx - 1)
                    process_include(raw, form, seam, current_dir, current_suite)
                }
            }
        }
        return (e < len) ? e + 1 : len + 1
    }
    if (kw == "if" || kw == "ifdef" || kw == "ifndef" || kw == "elif") {
        if (seam)
            return 0
        rest = substr(line, kwend + 1)
        if (line_has_platform_macro(rest))
            add_finding("shared-platform-conditional")
    }
    return 0
}

function scan_text(text, seam, dir, suite,    len, i, c, nextc, j, name, iscall, pskip) {
    current_dir = dir
    current_suite = suite
    len = length(text)
    i = 1
    line_only_space = 1
    while (i <= len) {
        c = substr(text, i, 1)
        if (c == "\n") {
            line_only_space = 1
            i++
            continue
        }
        if (line_only_space && c == "#") {
            pskip = parse_directive(text, i, len, seam)
            if (pskip > 0) {
                line_only_space = 0
                i = pskip
                continue
            }
            line_only_space = 0
            i++
            continue
        }
        if (c == " " || c == "\t" || c == "\f" || c == "\v") {
            i++
            continue
        }
        if (c == "/" && substr(text, i + 1, 1) == "/") {
            i = skip_line_comment(text, i, len)
            continue
        }
        if (c == "/" && substr(text, i + 1, 1) == "*") {
            i += 2
            while (i <= len) {
                if (substr(text, i, 1) == "\n") {
                    line_only_space = 1
                    i++
                    continue
                }
                if (substr(text, i, 1) == "*" && substr(text, i + 1, 1) == "/") {
                    i += 2
                    break
                }
                i++
            }
            continue
        }
        if (c == "\"" || c == "'") {
            line_only_space = 0
            i = skip_string(text, i, len, c)
            continue
        }
        if (is_ident_start(c)) {
            line_only_space = 0
            j = i + 1
            while (j <= len && is_ident_char(substr(text, j, 1)))
                j++
            name = substr(text, i, j - i)
            iscall = lookahead_call(text, j, len)
            if (iscall && name == hosted_entry_point)
                add_finding("hosted-main")
            if (iscall && (name in forbidden_call))
                add_finding("forbidden-call")
            else if (iscall && (name in seam_allowed_call)) {
                if (!seam)
                    add_finding("forbidden-call")
            } else if (name in forbidden_object)
                add_finding("forbidden-object")
            if (!seam && (name in shared_forbidden_object))
                add_finding("shared-forbidden-object")
            if (!seam && (name in shared_forbidden_symbol))
                add_finding("shared-forbidden-symbol")
            i = j
            continue
        }
        line_only_space = 0
        i++
    }
}

function normalize_include_raw(raw,    s, parts, pc, k, p, st, stc, i, abs) {
    s = trim(raw)
    gsub(/\\/, "/", s)
    abs = 0
    if (substr(s, 1, 1) == "/" || s ~ /^[A-Za-z]:\//)
        abs = 1
    NAS = abs
    ncomp_count = 0
    pc = split(s, parts, "/")
    stc = 0
    for (k = 1; k <= pc; k++) {
        p = parts[k]
        if (p == "" || p == ".")
            continue
        if (p == "..") {
            if (stc > 0 && st[stc] != "..")
                stc--
            else
                st[++stc] = ".."
        } else {
            st[++stc] = p
        }
    }
    delete NCOMP
    for (k = 1; k <= stc; k++)
        NCOMP[k] = st[k]
    ncomp_count = stc
    nnorm = ""
    for (k = 1; k <= stc; k++) {
        if (k > 1)
            nnorm = nnorm "/"
        nnorm = nnorm NCOMP[k]
    }
}

function combine_components(base,    parts, pc, k, p, st, stc, i) {
    stc = 0
    if (base != "") {
        pc = split(base, parts, "/")
        for (k = 1; k <= pc; k++) {
            p = parts[k]
            if (p == "" || p == ".")
                continue
            if (p == "..") {
                if (stc > 0 && st[stc] != "..")
                    stc--
                else
                    st[++stc] = ".."
            } else {
                st[++stc] = p
            }
        }
    }
    CESCAPE = 0
    for (i = 1; i <= ncomp_count; i++) {
        p = NCOMP[i]
        if (p == "..") {
            if (stc > 0 && st[stc] != "..")
                stc--
            else
                CESCAPE = 1
        } else if (p != "" && p != ".") {
            st[++stc] = p
        }
    }
    CPATH = ""
    for (i = 1; i <= stc; i++) {
        if (i > 1)
            CPATH = CPATH "/"
        CPATH = CPATH st[i]
    }
}

function banned_header_matches(    i, start, remain, name) {
    start = 1
    while (start <= ncomp_count && NCOMP[start] == "..")
        start++
    remain = ncomp_count - start + 1
    if (remain != 1)
        return 0
    name = NCOMP[start]
    return (name in banned_c_header)
}

function shared_forbidden_header_matches(    start, i, path, lower) {
    start = 1
    while (start <= ncomp_count && NCOMP[start] == "..")
        start++
    path = ""
    for (i = start; i <= ncomp_count; i++) {
        if (i > start)
            path = path "/"
        path = path NCOMP[i]
    }
    lower = tolower(path)
    return (lower in shared_forbidden_header)
}

function path_has_prefix(p, prefix) {
    return (length(p) >= length(prefix) && substr(p, 1, length(prefix)) == prefix)
}

function process_include(raw, form, seam, dir, suite,    cpath, cand, base, i, pfx, under_inc, arch_flag, base_name, lower_base, dcount, k) {
    # local arrays scratch are global in awk; calls are sequential
    normalize_include_raw(raw)

    if (seam) {
        if (banned_header_matches())
            add_finding("banned-header")
        return
    }

    if (NAS) {
        add_finding("shared-outside-root-include")
        return
    }
    combine_components(dir)
    if (CESCAPE) {
        add_finding("shared-outside-root-include")
        return
    }
    if (banned_header_matches()) {
        add_finding("banned-header")
        return
    }
    if (shared_forbidden_header_matches()) {
        add_finding("shared-forbidden-header")
        return
    }
    if (form == "<") {
        if (nnorm in allowed_std_header)
            return
        add_finding("shared-forbidden-header")
        return
    }

    # quoted shared: resolve existing project include
    cand = ""
    combine_components(dir)
    if (!CESCAPE && (CPATH in file_exists))
        cand = CPATH
    if (cand == "") {
        dcount = suite_dir_count[suite]
        for (k = 1; k <= dcount; k++) {
            combine_components(suite_dirs[suite, k])
            if (!CESCAPE && (CPATH in file_exists)) {
                cand = CPATH
                break
            }
        }
    }
    if (cand == "") {
        combine_components("include")
        if (!CESCAPE && (CPATH in file_exists))
            cand = CPATH
    }
    under_inc = (cand != "" && path_has_prefix(cand, "include/"))

    if (!under_inc) {
        arch_flag = 0
        for (i = 1; i <= ncomp_count; i++) {
            if (NCOMP[i] == "arch") {
                arch_flag = 1
                break
            }
        }
        if (!arch_flag && cand != "" && path_has_prefix(cand, "arch/"))
            arch_flag = 1
        if (!arch_flag && cand == "") {
            combine_components(dir)
            if (!CESCAPE && path_has_prefix(CPATH, "arch/"))
                arch_flag = 1
        }
        if (!arch_flag && cand == "") {
            dcount = suite_dir_count[suite]
            for (k = 1; k <= dcount; k++) {
                combine_components(suite_dirs[suite, k])
                if (!CESCAPE && path_has_prefix(CPATH, "arch/")) {
                    arch_flag = 1
                    break
                }
            }
        }
        if (!arch_flag) {
            base_name = (ncomp_count > 0) ? NCOMP[ncomp_count] : ""
            lower_base = tolower(base_name)
            if (lower_base in arch_basename)
                arch_flag = 1
        }
        if (arch_flag) {
            add_finding("shared-os-or-arch-header")
            return
        }
    }

    if (cand != "" &&
        (path_has_prefix(cand, "include/fundamental/") ||
         path_has_prefix(cand, "src/") ||
         path_has_prefix(cand, "tests/")))
        return
    add_finding("shared-unresolved-include")
}

function replace_literal(s, pat, repl,    out, pos, plen) {
    plen = length(pat)
    if (plen == 0)
        return s
    out = ""
    while ((pos = index(s, pat)) > 0) {
        out = out substr(s, 1, pos - 1) repl
        s = substr(s, pos + plen)
    }
    return out s
}

function replace_var_ci(s, name, repl,    lower_s, lower_name, out, pos, plen, candidate) {
    lower_name = tolower(name)
    plen = length(lower_name) + 2
    out = ""
    while (1) {
        lower_s = tolower(s)
        pos = index(lower_s, "%" lower_name "%")
        if (pos == 0)
            break
        out = out substr(s, 1, pos - 1) repl
        s = substr(s, pos + plen)
    }
    return out s
}

function collapse_absolute_to_relative(value,    parts, pc, k, p, st, stc, out, i) {
    # value uses '/' separators and may be absolute; returns relative to root or "" if outside
    stc = 0
    pc = split(value, parts, "/")
    for (k = 1; k <= pc; k++) {
        p = parts[k]
        if (p == "" || p == ".")
            continue
        if (p == "..") {
            if (stc > 0 && st[stc] != "..")
                stc--
            else
                return ""
        } else {
            st[++stc] = p
        }
    }
    out = ""
    for (i = 1; i <= stc; i++) {
        if (i > 1)
            out = out "/"
        out = out st[i]
    }
    # root is absolute normalized with '/'
    rparts_n = split(root, rparts, "/")
    rprefix = ""
    compact = 0
    for (i = 1; i <= rparts_n; i++) {
        if (rparts[i] == "")
            continue
        if (out != "" || i == rparts_n) {
            # build root components
        }
        if (compact > 0)
            rprefix = rprefix "/"
        rprefix = rprefix rparts[i]
        compact++
    }
    if (out == "")
        return ""
    if (out == rprefix)
        return ""
    if (length(out) > length(rprefix) && substr(out, 1, length(rprefix)) == rprefix && substr(out, length(rprefix) + 1, 1) == "/")
        return substr(out, length(rprefix) + 2)
    return ""
}

function normalize_abs_path(value,    s, parts, pc, k, p, st, stc, out, i) {
    s = value
    gsub(/\\/, "/", s)
    stc = 0
    pc = split(s, parts, "/")
    drive = ""
    start_k = 1
    if (pc >= 1 && parts[1] ~ /^[A-Za-z]:$/) {
        drive = parts[1]
        start_k = 2
    }
    for (k = start_k; k <= pc; k++) {
        p = parts[k]
        if (p == "" || p == ".")
            continue
        if (p == "..") {
            if (stc > 0 && st[stc] != "..")
                stc--
            else
                st[++stc] = ".."
        } else {
            st[++stc] = p
        }
    }
    out = drive
    for (i = 1; i <= stc; i++) {
        if (out != "")
            out = out "/"
        out = out st[i]
    }
    if (out == "")
        out = "/"
    return out
}

function expand_include_dir(raw, suite,    v, parts, pc, k, p, base, rel, out) {
    v = raw
    gsub(/\\/, "/", v)
    v = replace_literal(v, "$" "{PROJECT_ROOT}", root)
    v = replace_literal(v, "$" "{SCRIPT_DIR}", root "/tests/" suite)
    v = replace_literal(v, "$" "PROJECT_ROOT", root)
    v = replace_literal(v, "$" "SCRIPT_DIR", root "/tests/" suite)
    v = replace_literal(v, "%~dp0", root "/tests/" suite "/")
    v = replace_var_ci(v, "PROJECT_ROOT", root)
    v = replace_var_ci(v, "SCRIPT_DIR", root "/tests/" suite)
    if (v == "")
        return ""
    if (index(v, "$") > 0 || index(v, "%") > 0)
        return ""
    if (substr(v, 1, 1) == "/" || v ~ /^[A-Za-z]:\//) {
        # absolute: normalize then strip root prefix
        return collapse_absolute_to_relative(v)
    }
    # relative to tests/<suite>
    base = "tests/" suite
    # split relative value and collapse with base
    delete TMPCOMP
    tcount = 0
    pc = split(v, parts, "/")
    for (k = 1; k <= pc; k++) {
        p = parts[k]
        if (p == "" || p == ".")
            continue
        if (p == "..") {
            if (tcount > 0 && TMPCOMP[tcount] != "..") {
                tcount--
            } else {
                tcount++
                TMPCOMP[tcount] = p
            }
        } else {
            TMPCOMP[++tcount] = p
        }
    }
    # combine base + TMPCOMP
    stc = 0
    pc = split(base, parts, "/")
    for (k = 1; k <= pc; k++)
        if (parts[k] != "") st[++stc] = parts[k]
    for (k = 1; k <= tcount; k++) {
        p = TMPCOMP[k]
        if (p == "..") {
            if (stc > 0) stc--
            else return ""
        } else st[++stc] = p
    }
    out = ""
    for (k = 1; k <= stc; k++) {
        if (k > 1) out = out "/"
        out = out st[k]
    }
    return out
}

function parse_build_script_dirs(suite, scriptRel,    path, text, pos, len, p1, p2, flagpos, before, after, c, val, dir, k, dup, quote) {
    path = root "/" scriptRel
    text = read_whole_file(path)
    gsub(/\r/, "\n", text)
    len = length(text)
    pos = 1
    while (pos <= len) {
        p1 = index(substr(text, pos), "-I")
        p2 = index(substr(text, pos), "/I")
        if (p1 == 0 && p2 == 0)
            break
        if (p1 == 0) {
            flagpos = pos + p2 - 1
        } else if (p2 == 0) {
            flagpos = pos + p1 - 1
        } else {
            if (p1 <= p2) flagpos = pos + p1 - 1
            else flagpos = pos + p2 - 1
        }
        before = (flagpos > 1) ? substr(text, flagpos - 1, 1) : ""
        if (before != "" && before !~ /[ \t"'=]/) {
            pos = flagpos + 2
            continue
        }
        after = flagpos + 2
        while (after <= len && (substr(text, after, 1) == " " || substr(text, after, 1) == "\t"))
            after++
        if (after > len)
            break
        c = substr(text, after, 1)
        if (c == "\"" || c == "'") {
            quote = c
            k = after + 1
            while (k <= len && substr(text, k, 1) != quote)
                k++
            if (k > len)
                break
            val = substr(text, after + 1, k - after - 1)
            pos = k + 1
        } else {
            k = after
            while (k <= len && substr(text, k, 1) !~ /[ \t\n]/)
                k++
            val = substr(text, after, k - after)
            pos = k
        }
        dir = expand_include_dir(val, suite)
        if (dir != "") {
            dup = 0
            for (k = 1; k <= suite_dir_count[suite]; k++)
                if (suite_dirs[suite, k] == dir) dup = 1
            if (!dup) {
                suite_dir_count[suite]++
                suite_dirs[suite, suite_dir_count[suite]] = dir
            }
        }
    }
}

function load_suite_dirs(suite,    b, rel, s2, fname, ok) {
    if (suite == "") return
    if (suite in suite_parsed) return
    suite_parsed[suite] = 1
    suite_dir_count[suite] = 0
    for (b = 1; b <= build_script_count; b++) {
        rel = build_scripts[b]
        if (rel !~ /^tests\/[^\/]+\//) continue
        s2 = rel
        sub(/^tests\//, "", s2)
        sub(/\/.*$/, "", s2)
        if (s2 != suite) continue
        fname = rel
        sub(/^.*\//, "", fname)
        if (fname !~ /^build-.*-amd64.*\.(sh|bat)$/) continue
        parse_build_script_dirs(suite, rel)
    }
}
function bp_trim(s) {
    sub(/^[ \t\n\r]+/, "", s)
    sub(/[ \t\n\r]+$/, "", s)
    return s
}

function bp_finding(rule) {
    all_findings[bp_rel "\t" rule] = 1
}

function bp_reset(suite, kind, rel) {
    bp_suite = suite
    bp_kind = kind
    bp_rel = rel
    bp_unsup = 0
    bp_heredoc_bad = 0
    delete bp_vars
    delete bp_is_array
    delete bp_scalar
    delete bp_array_count
    delete bp_array_vals
    bp_tok_count = 0
    bp_cur = ""
    bp_cur_started = 0
    bp_split_mode = 0
    delete bp_tok
}

function bp_add_suite_dir(suite, dir,    k, dup) {
    if (dir == "")
        return
    dup = 0
    for (k = 1; k <= suite_dir_count[suite]; k++)
        if (suite_dirs[suite, k] == dir)
            dup = 1
    if (!dup) {
        suite_dir_count[suite]++
        suite_dirs[suite, suite_dir_count[suite]] = dir
    }
}

function bp_norm_path(value, suite,    s, anchored, parts, pc, k, p, st, stc, out, i) {
    s = value
    gsub(/\\/, "/", s)
    anchored = 0
    if (length(s) >= length(BP_SENT) && substr(s, 1, length(BP_SENT)) == BP_SENT) {
        anchored = 1
        s = substr(s, length(BP_SENT) + 1)
    } else if (substr(s, 1, 1) == "/" || s ~ /^[A-Za-z]:\//) {
        return ""
    }
    stc = 0
    if (!anchored) {
        if (suite != "") {
            st[++stc] = "tests"
            st[++stc] = suite
        } else {
            st[++stc] = "tests"
        }
    }
    pc = split(s, parts, "/")
    for (k = 1; k <= pc; k++) {
        p = parts[k]
        if (p == "" || p == ".")
            continue
        if (p == "..") {
            if (stc > 0)
                stc--
            else
                return ""
        } else {
            st[++stc] = p
        }
    }
    out = ""
    for (i = 1; i <= stc; i++) {
        if (i > 1)
            out = out "/"
        out = out st[i]
    }
    return out
}

function bp_tok_reset() {
    bp_tok_count = 0
    bp_cur = ""
    bp_cur_started = 0
    delete bp_tok
}

function bp_tok_flush() {
    if (bp_cur_started) {
        bp_tok_count++
        bp_tok[bp_tok_count] = bp_cur
    }
    bp_cur = ""
    bp_cur_started = 0
}

function bp_tok_append(s) {
    if (s != "") {
        bp_cur = bp_cur s
        bp_cur_started = 1
    }
}

function bp_tok_append_scalar(val, quoted,    len, i, c, j, run) {
    if (val == "") {
        if (quoted)
            bp_cur_started = 1
        return
    }
    if (quoted || !bp_split_mode) {
        bp_cur = bp_cur val
        bp_cur_started = 1
        return
    }
    len = length(val)
    i = 1
    while (i <= len) {
        c = substr(val, i, 1)
        if (c == " " || c == "\t" || c == "\n" || c == "\r") {
            if (bp_cur_started)
                bp_tok_flush()
            i++
            continue
        }
        j = i
        while (j <= len) {
            c = substr(val, j, 1)
            if (c == " " || c == "\t" || c == "\n" || c == "\r")
                break
            j++
        }
        run = substr(val, i, j - i)
        bp_cur = bp_cur run
        bp_cur_started = 1
        i = j
        if (i <= len)
            bp_tok_flush()
    }
}

function bp_tok_expand_array(name, quoted,    cnt, k, val) {
    cnt = bp_array_count[name]
    if (cnt <= 0)
        return
    for (k = 1; k <= cnt; k++) {
        val = bp_array_vals[name, k]
        if (k == 1 && bp_cur_started) {
            bp_cur = bp_cur val
            bp_tok_flush()
        } else {
            bp_tok_count++
            bp_tok[bp_tok_count] = val
        }
    }
}

function bp_lookup_scalar(name,    lname) {
    if (name in bp_vars) {
        if (bp_is_array[name]) {
            bp_unsup = 1
            return ""
        }
        return bp_scalar[name]
    }
    if (bp_kind == "sh") {
        if (name == "SCRIPT_DIR")
            return BP_SENT "/tests/" bp_suite
        if (name == "PROJECT_ROOT" || name == "ROOT")
            return BP_SENT
    } else {
        lname = tolower(name)
        if (lname == "script_dir")
            return BP_SENT "/tests/" bp_suite "/"
        if (lname == "project_root" || lname == "root")
            return BP_SENT
    }
    bp_unsup = 1
    return ""
}

function sh_handle_dollar(text, i, quoted,    len, j, c, k, cc, depth, q, content, arr_sub, name, val, bt) {
    len = length(text)
    j = i + 1
    if (j > len) {
        bp_unsup = 1
        bp_next_i = j
        return
    }
    c = substr(text, j, 1)
    if (c == "(") {
        bp_unsup = 1
        depth = 1
        k = j + 1
        q = 0
        while (k <= len) {
            cc = substr(text, k, 1)
            if (q == 1) {
                if (cc == "'")
                    q = 0
                k++
                continue
            }
            if (q == 2) {
                if (cc == "\\") {
                    k += 2
                    continue
                }
                if (cc == "\"")
                    q = 0
                k++
                continue
            }
            if (cc == "'") {
                q = 1
                k++
                continue
            }
            if (cc == "\"") {
                q = 2
                k++
                continue
            }
            if (cc == "(")
                depth++
            else if (cc == ")") {
                depth--
                if (depth == 0) {
                    k++
                    break
                }
            }
            k++
        }
        bp_next_i = k
        return
    }
    if (c == "{") {
        k = j + 1
        while (k <= len && substr(text, k, 1) != "}")
            k++
        if (k > len) {
            bp_unsup = 1
            bp_next_i = len + 1
            return
        }
        content = substr(text, j + 1, k - j - 1)
        bp_next_i = k + 1
        arr_sub = ""
        if (content ~ /^[A-Za-z_][A-Za-z0-9_]*$/) {
            name = content
        } else if (content ~ /^[A-Za-z_][A-Za-z0-9_]*\[@\]$/) {
            arr_sub = "@"
            name = substr(content, 1, length(content) - 3)
        } else if (content ~ /^[A-Za-z_][A-Za-z0-9_]*\[\*\]$/) {
            arr_sub = "*"
            name = substr(content, 1, length(content) - 3)
        } else {
            bp_unsup = 1
            return
        }
        if (arr_sub != "") {
            if (!(name in bp_vars) || !bp_is_array[name]) {
                bp_unsup = 1
                return
            }
            if (!quoted) {
                bp_unsup = 1
                return
            }
            bp_tok_expand_array(name, quoted)
            return
        }
        val = bp_lookup_scalar(name)
        if (bp_unsup)
            return
        bp_tok_append_scalar(val, quoted)
        return
    }
    if (c ~ /[A-Za-z_]/) {
        k = j
        while (k <= len && substr(text, k, 1) ~ /[A-Za-z0-9_]/)
            k++
        name = substr(text, j, k - j)
        bp_next_i = k
        val = bp_lookup_scalar(name)
        if (bp_unsup)
            return
        bp_tok_append_scalar(val, quoted)
        return
    }
    bp_unsup = 1
    bp_next_i = j + 1
}

function sh_parse_value(text, split_ws,    len, i, c, state, nextc, bt) {
    bp_tok_reset()
    bp_split_mode = split_ws
    len = length(text)
    i = 1
    state = 0
    while (i <= len) {
        c = substr(text, i, 1)
        if (state == 1) {
            if (c == "'") {
                state = 0
                i++
            } else {
                bp_cur = bp_cur c
                bp_cur_started = 1
                i++
            }
            continue
        }
        if (state == 2) {
            if (c == "\"") {
                state = 0
                i++
            } else if (c == "\\") {
                if (i < len) {
                    nextc = substr(text, i + 1, 1)
                    if (nextc == "\n") {
                        i += 2
                        continue
                    }
                    if (nextc == "$" || nextc == "\"" || nextc == "\\" || nextc == "`") {
                        bp_cur = bp_cur nextc
                        bp_cur_started = 1
                        i += 2
                    } else {
                        bp_cur = bp_cur c nextc
                        bp_cur_started = 1
                        i += 2
                    }
                } else {
                    i++
                }
            } else if (c == "`") {
                bp_unsup = 1
                bt = index(substr(text, i + 1), "`")
                if (bt > 0)
                    i = i + bt + 1
                else
                    i = len + 1
                bp_cur_started = 1
            } else if (c == "$") {
                sh_handle_dollar(text, i, 1)
                i = bp_next_i
            } else {
                bp_cur = bp_cur c
                bp_cur_started = 1
                i++
            }
            continue
        }
        if (c == " " || c == "\t" || c == "\n" || c == "\r") {
            if (split_ws) {
                if (bp_cur_started)
                    bp_tok_flush()
                i++
            } else {
                if (bp_cur_started)
                    bp_cur = bp_cur c
                i++
            }
            continue
        }
        if (c == "'") {
            state = 1
            bp_cur_started = 1
            i++
            continue
        }
        if (c == "\"") {
            state = 2
            bp_cur_started = 1
            i++
            continue
        }
        if (c == "\\") {
            if (i < len) {
                nextc = substr(text, i + 1, 1)
                if (nextc == "\n") {
                    i += 2
                    continue
                }
                bp_cur = bp_cur nextc
                bp_cur_started = 1
                i += 2
            } else {
                i++
            }
            continue
        }
        if (c == "`") {
            bp_unsup = 1
            bt = index(substr(text, i + 1), "`")
            if (bt > 0)
                i = i + bt + 1
            else
                i = len + 1
            bp_cur_started = 1
            continue
        }
        if (c == "$") {
            sh_handle_dollar(text, i, 0)
            i = bp_next_i
            continue
        }
        if (c == ">" || c == "<" || c == "|" || c == "&") {
            bp_unsup = 1
            i++
            continue
        }
        if (c == "(" || c == ")") {
            bp_unsup = 1
            i++
            continue
        }
        if (c == "{" || c == "}") {
            bp_unsup = 1
            bp_cur = bp_cur c
            bp_cur_started = 1
            i++
            continue
        }
        if (c == "*" || c == "?" || c == "[") {
            bp_unsup = 1
            bp_cur = bp_cur c
            bp_cur_started = 1
            i++
            continue
        }
        bp_cur = bp_cur c
        bp_cur_started = 1
        i++
    }
    if (state != 0)
        bp_unsup = 1
    if (split_ws) {
        if (bp_cur_started)
            bp_tok_flush()
    } else {
        if (bp_cur_started || bp_cur != "") {
            bp_tok_count = 1
            bp_tok[1] = bp_cur
        }
    }
}

function sh_is_script_dir_canon(rhs,    v) {
    v = rhs
    if (length(v) >= 2 && substr(v, 1, 1) == "\"" && substr(v, length(v), 1) == "\"")
        v = substr(v, 2, length(v) - 2)
    if (substr(v, 1, 5) != "$(cd ")
        return 0
    v = substr(v, 6)
    if (substr(v, 1, 1) == "\"")
        v = substr(v, 2)
    if (substr(v, 1, 10) != "$(dirname ")
        return 0
    v = substr(v, 11)
    if (substr(v, 1, 1) == "\"")
        v = substr(v, 2)
    if (substr(v, 1, 17) == "${BASH_SOURCE[0]}") {
        v = substr(v, 18)
    } else if (substr(v, 1, 14) == "${BASH_SOURCE}") {
        v = substr(v, 15)
    } else if (substr(v, 1, 12) == "$BASH_SOURCE") {
        v = substr(v, 13)
    } else if (substr(v, 1, 2) == "$0") {
        v = substr(v, 3)
    } else {
        return 0
    }
    if (substr(v, 1, 1) == "\"")
        v = substr(v, 2)
    if (substr(v, 1, 1) != ")")
        return 0
    v = substr(v, 2)
    if (substr(v, 1, 1) == "\"")
        v = substr(v, 2)
    if (v !~ /^[ \t]+&&[ \t]+pwd\)$/)
        return 0
    return 1
}

function sh_is_project_root_canon(rhs,    v) {
    v = rhs
    if (length(v) >= 2 && substr(v, 1, 1) == "\"" && substr(v, length(v), 1) == "\"")
        v = substr(v, 2, length(v) - 2)
    if (substr(v, 1, 5) != "$(cd ")
        return 0
    v = substr(v, 6)
    if (substr(v, 1, 1) == "\"")
        v = substr(v, 2)
    if (substr(v, 1, 11) == "$SCRIPT_DIR") {
        v = substr(v, 12)
    } else if (substr(v, 1, 13) == "${SCRIPT_DIR}") {
        v = substr(v, 14)
    } else {
        return 0
    }
    if (substr(v, 1, 6) != "/../..")
        return 0
    v = substr(v, 7)
    if (substr(v, 1, 1) == "\"")
        v = substr(v, 2)
    if (v !~ /^[ \t]+&&[ \t]+pwd\)$/)
        return 0
    return 1
}

function sh_extract_first_word(cmd,    len, i, c, state) {
    len = length(cmd)
    i = 1
    state = 0
    while (i <= len) {
        c = substr(cmd, i, 1)
        if (state == 1) {
            if (c == "'")
                state = 0
            i++
            continue
        }
        if (state == 2) {
            if (c == "\\") {
                i += 2
                continue
            }
            if (c == "\"")
                state = 0
            i++
            continue
        }
        if (c == " " || c == "\t" || c == "\n" || c == "\r")
            break
        if (c == "'") {
            state = 1
            i++
            continue
        }
        if (c == "\"") {
            state = 2
            i++
            continue
        }
        if (c == "\\") {
            i += 2
            continue
        }
        i++
    }
    return substr(cmd, 1, i - 1)
}

function sh_rhs_has_command_tail(rhs,    len, i, c, state, j) {
    len = length(rhs)
    state = 0
    i = 1
    while (i <= len) {
        c = substr(rhs, i, 1)
        if (state == 1) {
            if (c == "'")
                state = 0
            i++
            continue
        }
        if (state == 2) {
            if (c == "\\") {
                i += 2
                continue
            }
            if (c == "\"")
                state = 0
            i++
            continue
        }
        if (c == "'") {
            state = 1
            i++
            continue
        }
        if (c == "\"") {
            state = 2
            i++
            continue
        }
        if (c == "\\") {
            i += 2
            continue
        }
        if (c == " " || c == "\t" || c == "\n" || c == "\r") {
            j = i + 1
            while (j <= len) {
                c = substr(rhs, j, 1)
                if (c != " " && c != "\t" && c != "\n" && c != "\r")
                    break
                j++
            }
            if (j <= len)
                return 1
            return 0
        }
        i++
    }
    return 0
}

function sh_process_command(cmd,    c, len, i, j, name, rhs, plus, endpos, depth, state, inner, k, val, raw, cmdword) {
    cmd = bp_trim(cmd)
    if (cmd == "")
        return
    len = length(cmd)
    c = substr(cmd, 1, 1)
    if (c ~ /[A-Za-z_]/) {
        i = 1
        while (i <= len && substr(cmd, i, 1) ~ /[A-Za-z0-9_]/)
            i++
        name = substr(cmd, 1, i - 1)
        if (substr(cmd, i, 1) == "=" || (substr(cmd, i, 1) == "+" && substr(cmd, i + 1, 1) == "=")) {
            plus = (substr(cmd, i, 1) == "+")
            if (plus) {
                bp_finding("build-unsupported-construct")
                return
            }
            rhs = substr(cmd, i + 1)
            if (name == "IFS") {
                bp_finding("build-unsupported-construct")
                return
            }
            if ((name in bp_vars) && bp_is_array[name] &&
                substr(rhs, 1, 1) != "(") {
                bp_finding("build-unsupported-construct")
                return
            }
            if (name == "SCRIPT_DIR" && sh_is_script_dir_canon(rhs)) {
                bp_vars[name] = 1
                bp_is_array[name] = 0
                bp_scalar[name] = BP_SENT "/tests/" bp_suite
                return
            }
            if (name == "PROJECT_ROOT" && sh_is_project_root_canon(rhs)) {
                bp_vars[name] = 1
                bp_is_array[name] = 0
                bp_scalar[name] = BP_SENT
                return
            }
            if (substr(rhs, 1, 1) == "(") {
                depth = 0
                state = 0
                endpos = 0
                for (i = 1; i <= length(rhs); i++) {
                    c = substr(rhs, i, 1)
                    if (state == 1) {
                        if (c == "'")
                            state = 0
                        continue
                    }
                    if (state == 2) {
                        if (c == "\\") {
                            i++
                            continue
                        }
                        if (c == "\"")
                            state = 0
                        continue
                    }
                    if (c == "'") {
                        state = 1
                        continue
                    }
                    if (c == "\"") {
                        state = 2
                        continue
                    }
                    if (c == "\\") {
                        i++
                        continue
                    }
                    if (c == "(")
                        depth++
                    else if (c == ")") {
                        depth--
                        if (depth == 0) {
                            endpos = i
                            break
                        }
                    }
                }
                if (endpos == 0 || bp_trim(substr(rhs, endpos + 1)) != "") {
                    bp_finding("build-unsupported-construct")
                    return
                }
                inner = substr(rhs, 2, endpos - 2)
                bp_unsup = 0
                sh_parse_value(inner, 1)
                if (bp_unsup)
                    bp_finding("build-unsupported-construct")
                bp_vars[name] = 1
                bp_is_array[name] = 1
                bp_array_count[name] = bp_tok_count
                for (k = 1; k <= bp_tok_count; k++)
                    bp_array_vals[name, k] = bp_tok[k]
                return
            }
            if (sh_rhs_has_command_tail(rhs)) {
                bp_finding("build-unsupported-construct")
                return
            }
            bp_unsup = 0
            sh_parse_value(rhs, 0)
            if (bp_unsup)
                bp_finding("build-unsupported-construct")
            val = ""
            if (bp_tok_count > 0) {
                val = bp_tok[1]
                for (k = 2; k <= bp_tok_count; k++)
                    val = val " " bp_tok[k]
            }
            bp_vars[name] = 1
            bp_is_array[name] = 0
            bp_scalar[name] = val
            return
        }
    }
    raw = sh_extract_first_word(cmd)
    if (raw == "")
        return
    bp_unsup = 0
    sh_parse_value(raw, 1)
    if (bp_unsup) {
        bp_finding("build-unsupported-construct")
        return
    }
    if (bp_tok_count != 1 || bp_tok[1] ~ /[ \t\n\r]/) {
        bp_finding("build-unsupported-construct")
        return
    }
    bp_unsup = 0
    sh_parse_value(cmd, 1)
    if (bp_unsup) {
        bp_finding("build-unsupported-construct")
        return
    }
    if (bp_tok_count < 1)
        return
    if (bp_tok[1] == "gcc") {
        bp_check_invocation()
        return
    }
    cmdword = tolower(bp_tok[1])
    if (!(cmdword == "echo" || cmdword == "exit" || cmdword == "strip" ||
          cmdword == "set" || cmdword == "chmod" || cmdword == "cd" ||
          cmdword == "true" || cmdword == "false" || cmdword == ":"))
        bp_finding("build-unsupported-construct")
}

function sh_skip_heredocs(text,    lines, n, i, line, rest, delim, re_matched, out) {
    n = split(text, lines, "\n")
    out = ""
    i = 1
    while (i <= n) {
        line = lines[i]
        if (match(line, /^[ \t]*cat[ \t]+>[ \t]*[^ \t]+[ \t]*<<[ \t]*/)) {
            rest = substr(line, RLENGTH + 1)
            sub(/[ \t]+$/, "", rest)
            delim = ""
            if (rest ~ /^'[^']*'$/)
                delim = substr(rest, 2, length(rest) - 2)
            else if (rest ~ /^"[^"]*"$/)
                delim = substr(rest, 2, length(rest) - 2)
            else if (rest ~ /^[^ \t]+$/)
                delim = rest
            if (delim != "") {
                i++
                while (i <= n && lines[i] != delim)
                    i++
                if (i <= n)
                    i++
                else
                    bp_heredoc_bad = 1
                continue
            }
        }
        if (out != "")
            out = out "\n"
        out = out line
        i++
    }
    return out
}

function sh_strip_comments(text,    len, i, c, state, nextc, out, prev) {
    out = ""
    state = 0
    len = length(text)
    i = 1
    while (i <= len) {
        c = substr(text, i, 1)
        if (state == 1) {
            out = out c
            if (c == "'")
                state = 0
            i++
            continue
        }
        if (state == 2) {
            if (c == "\\") {
                if (i < len) {
                    nextc = substr(text, i + 1, 1)
                    if (nextc == "\n") {
                        i += 2
                        continue
                    }
                    out = out c nextc
                    i += 2
                    continue
                }
                out = out c
                i++
                continue
            }
            out = out c
            if (c == "\"")
                state = 0
            i++
            continue
        }
        if (c == "#") {
            prev = (i > 1) ? substr(text, i - 1, 1) : ""
            if (i == 1 || prev ~ /[ \t\n;|&()<>]/) {
                while (i <= len && substr(text, i, 1) != "\n")
                    i++
                continue
            }
        }
        if (c == "'") {
            state = 1
            out = out c
            i++
            continue
        }
        if (c == "\"") {
            state = 2
            out = out c
            i++
            continue
        }
        if (c == "\\") {
            if (i < len) {
                nextc = substr(text, i + 1, 1)
                if (nextc == "\n") {
                    i += 2
                    continue
                }
                out = out c nextc
                i += 2
                continue
            }
            out = out c
            i++
            continue
        }
        if (c == "<" && substr(text, i + 1, 1) == "<")
            bp_heredoc_bad = 1
        out = out c
        i++
    }
    return out
}

function sh_split_commands(text,    len, i, c, nextc, state, depth, cur, cmd) {
    delete bp_cmds
    bp_cmds_count = 0
    len = length(text)
    i = 1
    state = 0
    depth = 0
    cur = ""
    while (i <= len) {
        c = substr(text, i, 1)
        if (state == 1) {
            cur = cur c
            if (c == "'")
                state = 0
            i++
            continue
        }
        if (state == 2) {
            cur = cur c
            if (c == "\\") {
                if (i < len) {
                    cur = cur substr(text, i + 1, 1)
                    i += 2
                    continue
                }
                i++
                continue
            }
            if (c == "\"")
                state = 0
            i++
            continue
        }
        if (c == "'") {
            state = 1
            cur = cur c
            i++
            continue
        }
        if (c == "\"") {
            state = 2
            cur = cur c
            i++
            continue
        }
        if (c == "\\") {
            cur = cur c
            if (i < len) {
                cur = cur substr(text, i + 1, 1)
                i += 2
                continue
            }
            i++
            continue
        }
        if (c == "(") {
            depth++
            cur = cur c
            i++
            continue
        }
        if (c == ")") {
            if (depth > 0)
                depth--
            cur = cur c
            i++
            continue
        }
        if (c == "&" && substr(text, i + 1, 1) == "&") {
            if (depth == 0) {
                cmd = bp_trim(cur)
                if (cmd != "") {
                    bp_cmds_count++
                    bp_cmds[bp_cmds_count] = cmd
                }
                cur = ""
                i += 2
                continue
            }
            cur = cur "&&"
            i += 2
            continue
        }
        if (c == "|" && substr(text, i + 1, 1) == "|") {
            if (depth == 0) {
                cmd = bp_trim(cur)
                if (cmd != "") {
                    bp_cmds_count++
                    bp_cmds[bp_cmds_count] = cmd
                }
                cur = ""
                i += 2
                continue
            }
            cur = cur "||"
            i += 2
            continue
        }
        if (depth == 0 && (c == "\n" || c == ";")) {
            cmd = bp_trim(cur)
            if (cmd != "") {
                bp_cmds_count++
                bp_cmds[bp_cmds_count] = cmd
            }
            cur = ""
            i++
            continue
        }
        cur = cur c
        i++
    }
    cmd = bp_trim(cur)
    if (cmd != "") {
        bp_cmds_count++
        bp_cmds[bp_cmds_count] = cmd
    }
}

function bat_add_command(line,    first, idx) {
    line = bp_trim(line)
    if (line == "")
        return
    first = tolower(substr(line, 1, 3))
    if (substr(line, 1, 2) == "::")
        return
    if (first == "rem" && (length(line) == 3 || substr(line, 4, 1) ~ /[ \t]/))
        return
    idx = 1
    while (idx <= length(line) && (substr(line, idx, 1) == " " || substr(line, idx, 1) == "\t"))
        idx++
    if (substr(line, idx, 1) == "@")
        line = substr(line, 1, idx - 1) substr(line, idx + 1)
    line = bp_trim(line)
    if (line == "")
        return
    bp_cmds_count++
    bp_cmds[bp_cmds_count] = line
}

function bat_is_rem_line(line,    len, i, c, word) {
    len = length(line)
    i = 1
    while (i <= len && substr(line, i, 1) ~ /[ \t]/)
        i++
    if (i <= len && substr(line, i, 1) == "@")
        i++
    word = tolower(substr(line, i, 3))
    if (word != "rem")
        return 0
    if (i + 3 > len)
        return 1
    c = substr(line, i + 3, 1)
    if (c == " " || c == "\t")
        return 1
    return 0
}

function bat_split_commands(text,    n, raw, i, line, cur, q, k, c, cont) {
    delete bp_cmds
    bp_cmds_count = 0
    n = split(text, raw, "\n")
    cur = ""
    q = 0
    for (i = 1; i <= n; i++) {
        line = raw[i]
        cont = 0
        if (bat_is_rem_line(line)) {
            if (bat_bad_caret_or_quote(line))
                bp_finding("build-unsupported-construct")
        } else if (length(line) > 0) {
            for (k = 1; k < length(line); k++) {
                c = substr(line, k, 1)
                if (c == "\"")
                    q = 1 - q
            }
            c = substr(line, length(line), 1)
            if (c == "^" && !q) {
                cont = 1
                line = substr(line, 1, length(line) - 1)
                if (bat_bad_caret_or_quote(line))
                    bp_finding("build-unsupported-construct")
            } else {
                if (c == "\"")
                    q = 1 - q
                if (bat_bad_caret_or_quote(line))
                    bp_finding("build-unsupported-construct")
            }
        }
        cur = cur line
        if (!cont) {
            bat_add_command(cur)
            cur = ""
            q = 0
        }
    }
    if (cur != "")
        bat_add_command(cur)
}

function bat_expand_string(text,    len, i, c, k, lname, name, val, quote) {
    len = length(text)
    i = 1
    quote = 0
    val = ""
    while (i <= len) {
        c = substr(text, i, 1)
        if (c == "\"") {
            quote = 1 - quote
            val = val c
            i++
            continue
        }
        if (c == "^") {
            if (!quote)
                bp_unsup = 1
            val = val c
            i++
            continue
        }
        if (c == "!") {
            bp_unsup = 1
            val = val c
            i++
            continue
        }
        if (c == ">" || c == "<" || c == "|" || c == "&" ||
            c == "(" || c == ")") {
            if (!quote)
                bp_unsup = 1
            val = val c
            i++
            continue
        }
        if (c == "%") {
            if (tolower(substr(text, i, 5)) == "%~dp0") {
                val = val BP_SENT "/tests/" bp_suite "/"
                i += 5
                continue
            }
            if (substr(text, i, 2) == "%~") {
                bp_unsup = 1
                val = val c
                i++
                continue
            }
            k = index(substr(text, i + 1), "%")
            if (k == 0) {
                bp_unsup = 1
                val = val c
                i++
                continue
            }
            name = substr(text, i + 1, k - 1)
            i = i + k + 1
            lname = tolower(name)
            if (name == "") {
                bp_unsup = 1
                continue
            }
            if (lname in bp_vars) {
                val = val bp_scalar[lname]
            } else if (lname == "script_dir") {
                val = val BP_SENT "/tests/" bp_suite "/"
            } else if (lname == "project_root" || lname == "root") {
                val = val BP_SENT
            } else {
                bp_unsup = 1
            }
            continue
        }
        val = val c
        i++
    }
    if (quote)
        bp_unsup = 1
    return val
}

function bat_extract_first_word(cmd,    len, i, c, quote) {
    len = length(cmd)
    i = 1
    quote = 0
    while (i <= len) {
        c = substr(cmd, i, 1)
        if (c == "\"") {
            quote = 1 - quote
            i++
            continue
        }
        if (!quote && (c == " " || c == "\t" || c == "\n" || c == "\r"))
            break
        i++
    }
    return substr(cmd, 1, i - 1)
}

function bat_tokenize(text,    len, i, c, quote) {
    bp_tok_reset()
    len = length(text)
    i = 1
    quote = 0
    while (i <= len) {
        c = substr(text, i, 1)
        if (c == "\"") {
            quote = 1 - quote
            bp_cur_started = 1
            i++
            continue
        }
        if (!quote && (c == " " || c == "\t" || c == "\n" || c == "\r")) {
            if (bp_cur_started)
                bp_tok_flush()
            i++
            continue
        }
        if (!quote && (c == ">" || c == "<" || c == "|" || c == "&" ||
                       c == "(" || c == ")")) {
            bp_unsup = 1
            if (bp_cur_started)
                bp_tok_flush()
            i++
            continue
        }
        bp_cur = bp_cur c
        bp_cur_started = 1
        i++
    }
    if (quote)
        bp_unsup = 1
    if (bp_cur_started)
        bp_tok_flush()
}

function bat_has_forbidden_word(t) {
    if (t ~ /(^|[^a-z0-9_])(gcc|call|eval|cmd|powershell|pwsh|start|sh|bash|wsl)([^a-z0-9_]|$)/)
        return 1
    return 0
}

function bat_bad_caret_or_quote(text,    len, i, c, quote, caret) {
    len = length(text)
    quote = 0
    caret = 0
    for (i = 1; i <= len; i++) {
        c = substr(text, i, 1)
        if (c == "\"")
            quote = 1 - quote
        else if (c == "^" && !quote)
            caret = 1
    }
    if (caret)
        return 1
    return 0
}

function bat_has_unquoted_meta(text,    len, i, c, quote) {
    len = length(text)
    quote = 0
    for (i = 1; i <= len; i++) {
        c = substr(text, i, 1)
        if (c == "\"") {
            quote = 1 - quote
            continue
        }
        if (!quote && (c == "&" || c == "|" || c == ">" || c == "<" ||
                       c == "(" || c == ")"))
            return 1
    }
    return 0
}

function bat_check_if(cmd,    len, i, c, quote, lp, oc, cc, bad, cond, tl) {
    len = length(cmd)
    quote = 0
    lp = 0
    oc = 0
    cc = 0
    bad = 0
    for (i = 1; i <= len; i++) {
        c = substr(cmd, i, 1)
        if (c == "\"") {
            quote = 1 - quote
            continue
        }
        if (quote)
            continue
        if (c == "(") {
            oc++
            if (lp == 0)
                lp = i
        } else if (c == ")") {
            cc++
        } else if (c == "&" || c == "|" || c == "<" || c == ">") {
            bad = 1
        }
    }
    if (bad)
        return 0
    if (oc == 0 && cc == 0) {
        tl = tolower(cmd)
        if (tl ~ /^if[ \t]+%errorlevel%[ \t]+(equ|neq|lss|leq|gtr|geq)[ \t]+[0-9]+[ \t]+exit[ \t]+\/b[ \t]+[0-9]+[ \t]*$/)
            return 1
        if (tl ~ /^if[ \t]+%errorlevel%[ \t]+(equ|neq|lss|leq|gtr|geq)[ \t]+[0-9]+[ \t]+echo[ \t]+[^%&|<>()^"]+$/)
            return 1
        if (tl ~ /^if[ \t]+[^%&|<>()^"!]+[ \t]+(echo[ \t]+[^%&|<>()^"]+|exit[ \t]+\/b[ \t]+[0-9]+)[ \t]*$/)
            return 1
        return 0
    }
    if (oc == 1 && cc == 0) {
        if (bp_trim(substr(cmd, lp + 1)) != "")
            return 0
        cond = substr(cmd, 1, lp - 1)
        if (bat_has_forbidden_word(tolower(cond)))
            return 0
        return 1
    }
    return 0
}

function bat_process_command(cmd,    first_raw, first_word, rest, eq, left, value, expanded, first_exp, fe_lower) {
    cmd = bp_trim(cmd)
    if (cmd == "")
        return
    if (bat_bad_caret_or_quote(cmd)) {
        bp_finding("build-unsupported-construct")
        return
    }
    if (substr(cmd, 1, 1) == "@") {
        bp_finding("build-unsupported-construct")
        return
    }
    first_raw = bat_extract_first_word(cmd)
    first_word = tolower(bp_trim(first_raw))
    if (first_word == "if") {
        if (!bat_check_if(cmd))
            bp_finding("build-unsupported-construct")
        return
    }
    if (cmd == ")")
        return
    if (first_word == "set") {
        if (bat_has_unquoted_meta(cmd)) {
            bp_finding("build-unsupported-construct")
            return
        }
        rest = cmd
        sub(/^[ \t]*[Ss][Ee][Tt][ \t]*/, "", rest)
        eq = index(rest, "=")
        if (eq <= 1) {
            bp_finding("build-unsupported-construct")
            return
        }
        left = substr(rest, 1, eq - 1)
        if (left !~ /^[A-Za-z_][A-Za-z0-9_]*$/) {
            bp_finding("build-unsupported-construct")
            return
        }
        left = tolower(left)
        value = substr(rest, eq + 1)
        if (value ~ /["^]/) {
            bp_finding("build-unsupported-construct")
            return
        }
        bp_unsup = 0
        expanded = bat_expand_string(value)
        if (bp_unsup) {
            bp_finding("build-unsupported-construct")
            return
        }
        bp_vars[left] = 1
        bp_scalar[left] = expanded
        return
    }
    if (first_word == "echo" || first_word == "exit" || first_word == "strip" ||
        first_word == "setlocal" || first_word == "chmod" || first_word == "cd" ||
        first_word == "true" || first_word == "false" ||
        first_word == "nm" || first_word == "findstr") {
        if (bat_has_unquoted_meta(cmd))
            bp_finding("build-unsupported-construct")
        return
    }
    bp_unsup = 0
    first_exp = bat_expand_string(first_raw)
    if (bp_unsup) {
        bp_finding("build-unsupported-construct")
        return
    }
    gsub(/"/, "", first_exp)
    first_exp = bp_trim(first_exp)
    if (first_exp ~ /[ \t\n\r]/) {
        bp_finding("build-unsupported-construct")
        return
    }
    fe_lower = tolower(first_exp)
    if (fe_lower != "gcc") {
        bp_finding("build-unsupported-construct")
        return
    }
    bp_unsup = 0
    expanded = bat_expand_string(cmd)
    if (bp_unsup) {
        bp_finding("build-unsupported-construct")
        return
    }
    bat_tokenize(expanded)
    if (bp_unsup) {
        bp_finding("build-unsupported-construct")
        return
    }
    bp_check_invocation()
}

function bp_has_token(tok,    k) {
    for (k = 1; k <= bp_tok_count; k++)
        if (bp_tok[k] == tok)
            return 1
    return 0
}

function bp_check_invocation(    is_c, k, tok, path, norm, req, name, req_startup, i, opt_count, opt_tok) {
    is_c = 0
    for (k = 1; k <= bp_tok_count; k++) {
        if (bp_tok[k] == "-c")
            is_c = 1
    }
    if (bp_compile_flag != "" && !bp_has_token(bp_compile_flag))
        bp_finding("build-missing-ffreestanding")
    if (bp_opt_flag != "") {
        opt_count = 0
        opt_tok = ""
        for (k = 1; k <= bp_tok_count; k++) {
            tok = bp_tok[k]
            if (substr(tok, 1, 2) == "-O") {
                opt_count++
                opt_tok = tok
            }
        }
        if (opt_count != 1 || opt_tok != bp_opt_flag)
            bp_finding("build-missing-os")
    }
    if (bp_no_builtin_flag != "" && !bp_has_token(bp_no_builtin_flag))
        bp_finding("build-missing-no-builtin")
    if (bp_no_loop_flag != "" && !bp_has_token(bp_no_loop_flag))
        bp_finding("build-missing-no-tree-loop-distribute-patterns")
    if (!is_c) {
        if (bp_link_flag != "" && !bp_has_token(bp_link_flag))
            bp_finding("build-missing-nostdlib")
        req_startup = (bp_kind == "bat") ? bp_startup_win : bp_startup_linux
        req = (bp_kind == "bat") ? bp_link_flag_win : bp_env_linux
    }
    for (k = 1; k <= bp_tok_count; k++)
        bp_norm[k] = bp_norm_path(bp_tok[k], bp_suite)
    if (!is_c) {
        if (req_startup != "") {
            found = 0
            for (k = 1; k <= bp_tok_count; k++)
                if (bp_norm[k] == req_startup)
                    found = 1
            if (!found)
                bp_finding("build-missing-startup-source")
        }
        if (bp_kind == "sh") {
            if (bp_env_linux != "") {
                found = 0
                for (k = 1; k <= bp_tok_count; k++)
                    if (bp_norm[k] == bp_env_linux)
                        found = 1
                if (!found)
                    bp_finding("build-missing-env-source")
            }
        } else {
            if (req != "" && !bp_has_token(req))
                bp_finding("build-missing-console-subsystem")
        }
    }
    for (k = 1; k <= bp_tok_count; k++) {
        tok = bp_tok[k]
        if (substr(tok, 1, 1) == "@")
            bp_finding("build-unsupported-construct")
    }
    for (k = 1; k <= bp_tok_count; k++) {
        tok = bp_tok[k]
        if (tok in build_forbidden_flag)
            bp_finding("build-forbidden-flag")
    }
    for (k = 1; k <= bp_tok_count; k++) {
        tok = bp_tok[k]
        name = ""
        if (substr(tok, 1, 2) == "-l" && length(tok) > 2) {
            name = substr(tok, 3)
        } else if (tok == "-l" && k < bp_tok_count) {
            name = bp_tok[k + 1]
            k++
        }
        if (name != "") {
            if (bp_kind == "sh") {
                bp_finding("build-forbidden-import-lib")
            } else if (!(name in build_allowed_import_lib)) {
                bp_finding("build-forbidden-import-lib")
            }
        }
    }
    for (k = 1; k <= bp_tok_count; k++) {
        tok = bp_tok[k]
        path = ""
        if (substr(tok, 1, 2) == "-I" && length(tok) > 2) {
            path = substr(tok, 3)
        } else if (tok == "-I" && k < bp_tok_count) {
            path = bp_tok[k + 1]
        } else if (substr(tok, 1, 2) == "/I" && length(tok) > 2) {
            path = substr(tok, 3)
        } else if (tok == "/I" && k < bp_tok_count) {
            path = bp_tok[k + 1]
        }
        if (path != "") {
            norm = bp_norm_path(path, bp_suite)
            if (norm != "")
                bp_add_suite_dir(bp_suite, norm)
        }
    }
}

function scan_build_script(rel,    path, text, kind, suite, s2, i, cmd) {
    path = root "/" rel
    text = read_whole_file(path)
    kind = (rel ~ /\.bat$/) ? "bat" : "sh"
    s2 = rel
    sub(/^tests\//, "", s2)
    sub(/\/.*$/, "", s2)
    suite = s2
    bp_reset(suite, kind, rel)
    gsub(/\r\n/, "\n", text)
    gsub(/\r/, "\n", text)
    if (kind == "sh") {
        text = sh_skip_heredocs(text)
        text = sh_strip_comments(text)
        if (bp_heredoc_bad)
            bp_finding("build-unsupported-construct")
        sh_split_commands(text)
        for (i = 1; i <= bp_cmds_count; i++)
            sh_process_command(bp_cmds[i])
    } else {
        bat_split_commands(text)
        for (i = 1; i <= bp_cmds_count; i++)
            bat_process_command(bp_cmds[i])
    }
}

AWK

run_scan() {
    local scan_root="$1"
    local meta="$WORK/meta.$$.$RANDOM.txt"
    : > "$meta"
    local sub d f rel
    for sub in include src tests arch; do
        d="$scan_root/$sub"
        [ -d "$d" ] || continue
        find "$d" -type f -print 2>/dev/null | LC_ALL=C sort | while IFS= read -r f; do
            rel="${f#"$scan_root"/}"
            printf 'F\t%s\n' "$rel"
            case "$rel" in
                tests/*)
                    printf 'S\t%s\n' "$rel"
                    printf 'B\t%s\n' "$rel"
                    ;;
            esac
        done >> "$meta"
    done
    LC_ALL=C POLICY_ROOT="$scan_root" POLICY_RULES="$RULES" POLICY_META="$meta" \
        awk -f "$WORK/scan.awk" < /dev/null
    local rc=$?
    rm -f "$meta"
    return $rc
}

if [ "$PARITY_MODE" -eq 0 ]; then
    run_scan "$ROOT"
    exit $?
fi

manifest="$PARITY/manifest.tsv"
if [ ! -f "$manifest" ]; then
    echo "Parity manifest not found: $manifest" >&2
    exit 2
fi

case_count=0
mismatches=0
case_index=0
while IFS= read -r raw_line || [ -n "$raw_line" ]; do
    line="${raw_line%$'\r'}"
    case "$line" in
        ""|"#"*) continue ;;
    esac
    case_count=$((case_count + 1))
    case_index=$((case_index + 1))
    IFS=$'\t' read -r case_id expected_exit expected_findings extra <<EOF
$line
EOF
    if [ -z "${case_id:-}" ] || [ -z "${expected_exit:-}" ] || [ -z "${expected_findings:-}" ] || [ -n "${extra:-}" ]; then
        echo "Malformed parity manifest line: $line" >&2
        exit 2
    fi
    case_src="$PARITY/cases/$case_id"
    if [ ! -d "$case_src" ]; then
        echo "Parity case directory missing: $case_id" >&2
        exit 2
    fi
    case_root="$WORK/case_$case_index"
    mkdir -p "$case_root"
    (cd "$case_src" && find . -mindepth 1 -print0) | while IFS= read -r -d '' entry; do
        rel="${entry#./}"
        if [ -d "$case_src/$rel" ]; then
            mkdir -p "$case_root/$rel"
        elif [ -f "$case_src/$rel" ]; then
            mkdir -p "$case_root/$(dirname -- "$rel")"
            cp -- "$case_src/$rel" "$case_root/$rel"
        fi
    done
    # strip final .fixture suffix from materialized files
    find "$case_root" -type f -name '*.fixture' -print 2>/dev/null | while IFS= read -r f; do
        target="${f%.fixture}"
        mv -- "$f" "$target"
    done

    output="$(run_scan "$case_root" 2>&1)"
    actual_exit=$?
    actual_findings=""
    if [ "$actual_exit" -eq 0 ]; then
        actual_findings="-"
    elif printf '%s\n' "$output" | grep -qx "No suite-built test source found to audit"; then
        actual_findings="EMPTY_SCAN"
    else
        actual_findings="$(printf '%s\n' "$output" | awk 'BEGIN{first=1} { if (!first) printf ";"; printf "%s", $0; first=0 }')"
    fi
    if [ "$actual_exit" != "$expected_exit" ] || [ "$actual_findings" != "$expected_findings" ]; then
        echo "PARITY MISMATCH $case_id: expected_exit=$expected_exit actual_exit=$actual_exit expected_findings=$expected_findings actual_findings=$actual_findings"
        mismatches=$((mismatches + 1))
    fi
done < "$manifest"

if [ "$mismatches" -gt 0 ]; then
    exit 1
fi
echo "Policy parity check passed ($case_count cases)"
exit 0
