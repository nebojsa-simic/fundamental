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

    split("exempt_file banned_c_header allowed_std_header shared_forbidden_header platform_macro forbidden_call forbidden_object shared_forbidden_object shared_forbidden_symbol seam_allowed_call", known_keys, " ")
    for (i in known_keys)
        known[known_keys[i]] = 1

    if (!read_rules(rules_path))
        exit 2
    if (!read_meta(meta_path))
        exit 2

    audited = 0
    for (idx = 1; idx <= scanned_count; idx++) {
        rel = scanned[idx]
        if (rel in exempt_file)
            continue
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
        sep = index(key, "	")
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
    print "Test source policy check passed (" audited " files audited)"
    exit 0
}

function trim(s) {
    sub(/^[ \t\r\v\f]+/, "", s)
    sub(/[ \t\r\v\f]+$/, "", s)
    return s
}

function read_rules(path,    line, key, val, eq, n, f, rc) {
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
                if (val != "") {
                    if (key == "exempt_file") exempt_file[val] = 1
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
    load_suite_dirs(suite)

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
