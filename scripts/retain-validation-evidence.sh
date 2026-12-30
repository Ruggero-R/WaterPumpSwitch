#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
evidence_dir="$repo_root/docs/evidence"
mkdir -p "$evidence_dir"

cd "$repo_root"

{
    printf 'timestamp_utc=%s\n' "$(date -u +%Y-%m-%dT%H:%M:%SZ)"
    printf 'git_commit=%s\n' "$(git rev-parse HEAD)"
    printf 'git_branch=%s\n' "$(git branch --show-current)"
    if git diff --quiet --ignore-submodules HEAD -- &&
        test -z "$(git ls-files --others --exclude-standard)"; then
        printf 'git_worktree_dirty=false\n'
    else
        printf 'git_worktree_dirty=true\n'
    fi
    printf 'git_tracked_diff_fingerprint=%s\n' \
        "$(git diff --binary HEAD -- | git hash-object --stdin)"
    printf 'cmake=%s\n' "$(cmake --version | head -n 1)"
    printf 'ctest=%s\n' "$(ctest --version | head -n 1)"
    printf 'arduino_cli=%s\n' "$(arduino-cli version)"
} > "$evidence_dir/issue-20-config.txt"

cmake -S "$repo_root" -B "$repo_root/build" \
    2>&1 | tee "$evidence_dir/issue-20-cmake-configure.log"
cmake --build "$repo_root/build" \
    2>&1 | tee "$evidence_dir/issue-20-native-build.log"
ctest --test-dir "$repo_root/build" --output-on-failure \
    --output-junit "$evidence_dir/issue-20-native-tests.xml" \
    2>&1 | tee "$evidence_dir/issue-20-native-tests.log"

arduino-cli compile --profile opta "$repo_root/sketches/Opta" \
    2>&1 | tee "$evidence_dir/issue-20-opta-build.log"
arduino-cli compile --profile giga "$repo_root/sketches/Giga" \
    2>&1 | tee "$evidence_dir/issue-20-giga-build.log"
