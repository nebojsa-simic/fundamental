# Proposal

## Why

Fundamental has no CI and its releases (`v0.1.0`–`v0.3.0`) were tagged and published manually with no release assets. Consumers either vendor a sibling checkout or `fundamental-cli` downloads a GitHub codeload tag archive with no checksum evidence. Publishing a tested, checksummed source archive automatically on every merge removes the manual release step and gives both manual users and `fundamental-cli` one stable, verifiable artifact to consume.

## What Changes

- **New**: Automatic release on merge - every commit that lands on `main` through a squash-merged PR is verified and published as its own tagged GitHub Release
- **New**: Branch-name driven versioning - `major/*` bumps major, `feature/*` bumps minor, any other branch prefix bumps patch; the tag `vX.Y.Z` points directly at the released commit with no committed version file and no release-bot commit on `main`
- **New**: `.github/workflows/release.yml` and `.github/workflows/verify.yml` - reusable full Windows + Linux verification matrix (test runners, test-source policy gates, build-script check, format check, demo runner) on pull requests targeting `main` and before publishing, with pinned toolchains (PowerShell 7.7.1 and MinGW GCC 16.2.0 r3 on Windows, `clang-format` 22.1.8 on Linux) and SHA-pinned GitHub Actions, an optional `workflow_call` `ref` input to verify a specific candidate commit's tree, and a single aggregate `verify` required check
- **New**: Curated release archive - `fundamental-src.tar.gz` containing `fundamental-vX.Y.Z/{arch,include,src,.opencode/skills,README.md,LICENSE}` plus `fundamental-src.tar.gz.sha256`, with latest and pinned download URLs
- **New**: HTTP cross-host HTTPS redirect support - the HTTP client follows absolute `https://` redirects to another host (re-resolving DNS, updating TLS host/SNI and Host header) and HTTP-to-HTTPS upgrades so GitHub release asset downloads work; scheme and same-host matching are case-insensitive, the `Location` host is copied as written, `Location` values are strictly validated (including visible-ASCII path/query bytes and length limits), cross-host plain `http://` redirects and HTTPS-to-HTTP downgrades are rejected, and caller extra headers are dropped once a redirect changes host or scheme. Initial request target validation is tightened: NULL `req`/`out` keep `ERROR_CODE_NULL_POINTER`; an empty or >255-byte initial host, and an empty or >=2048-byte initial path, fail immediately with `ERROR_CODE_INVALID_ARGUMENT` (a NULL host previously returned `ERROR_CODE_NULL_POINTER` and now joins this check; hosts were never truncated, while the initial path is now rejected instead of truncated)
- **New**: `fundamental-cli` consumes the release archive - `fun init` / `fun install` / `fun update` download `fundamental-src.tar.gz`, verify it against the release `.sha256`, keep tag/digest pinning, and derive `vendor/fundamental/VERSION` from the resolved tag (separate change in `fundamental-cli`)
- **New**: README release/download section with copyable latest and pinned `curl` commands, checksum verification, `fun` usage, manual vendoring and a coding-agent block
- **New**: Maintainer release runbook in `docs/release.md` covering triggers, branch naming, verification, rollback, skipping and recovery
- **Modified**: `http-client` redirect requirements - absolute HTTPS redirects to a different host and HTTP-to-HTTPS upgrades are followed with case-insensitive scheme and same-host matching; HTTPS-to-HTTP downgrade, cross-host plain `http://`, empty/OWS-only/malformed/overlong `Location` (including invalid path/query bytes), and redirect-limit exhaustion on responses carrying `Location` are rejected with an error; extra headers are omitted after a host or scheme change. Initial target validation rejects NULL/empty/>255-byte host and empty or >=2048-byte `req->path` with `ERROR_CODE_INVALID_ARGUMENT` (NULL `req`/`out` keep `ERROR_CODE_NULL_POINTER`; NULL host previously returned `ERROR_CODE_NULL_POINTER`), never truncating
- **Modified**: Repository settings - `main` accepts changes only through squash-merged pull requests with required checks

## Capabilities

### New Capabilities

- `automatic-release`: Merge-triggered, one-release-per-commit tagging with branch-name version bumps, tags-only versioning, skip/failure handling and idempotent reruns
- `release-verification`: Native Windows and Linux verification matrix gating pull requests and releases, plus release archive validation before publishing
- `release-archive`: Static-name source archive asset with fixed top-level folder and contents, SHA-256 companion file, and latest/pinned URL forms
- `release-notes`: Per-release notes generated from the merged PR, with a breaking-changes section for `major/*` branches
- `release-documentation`: README download/installation guidance and the maintainer release runbook

### Modified Capabilities

- `http-client`: Redirect handling gains absolute HTTPS cross-host redirects and HTTP-to-HTTPS upgrades with case-insensitive scheme and same-host matching and validated `Location` parsing (visible-ASCII path/query bytes, limits), and rejects TLS-to-plain-HTTP downgrade, cross-host plain `http://`, empty/OWS-only/malformed/overlong `Location`, and redirect-limit exhaustion; extra headers are not forwarded after a host or scheme change. Initial target validation changes error semantics: NULL `req`/`out` keep `ERROR_CODE_NULL_POINTER`; NULL, empty, or >255-byte host now return `ERROR_CODE_INVALID_ARGUMENT` (previously a NULL host returned `ERROR_CODE_NULL_POINTER`; hosts were never truncated), and an empty or >=2048-byte `req->path` returns `ERROR_CODE_INVALID_ARGUMENT` instead of truncating

## Impact

- **CI/CD**: New GitHub Actions workflows for pull-request verification and push-to-`main` releases
- **Library**: `http` module redirect handling and initial target validation, its header documentation (including the updated DNS scope and `HttpGet` contract), and its tests (`src/http/http.c`, `include/fundamental/http/http.h`, `tests/http/`); `src/http/http.c` now calls `fun_dns_resolve`, so build scripts linking it must also link `src/dns/dns.c` (`demos/github-fetch` already does; `tests/http` uses a test double)
- **Repository settings**: squash-only merges and branch protection on `main` with required checks
- **Docs**: README release/download/agent sections; `docs/release.md` runbook
- **Cross-repo**: `fundamental-cli` GitHub dependency/vendoring path (`fun init`, `fun install`, `fun update`) and its OpenSpec specs/tests consume the release archive and verify its checksum
- **Versioning**: SemVer tags `vX.Y.Z` on merged commits; no committed `VERSION` file in this repository
- **Tracking**: GitHub epic #44 (https://github.com/nebojsa-simic/fundamental/issues/44) and subtasks #45-#53
