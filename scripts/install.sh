#!/usr/bin/env bash
set -euo pipefail

base_commit="aa5678cb25a1d02c75dbf5f64da77b104c17b79b"
source_root="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
target="${1:-}"

if [[ -z "$target" || ! -d "$target/.git" ]]; then
    echo "Usage: $0 /path/to/ai-passport" >&2
    exit 2
fi

actual_commit="$(git -C "$target" rev-parse HEAD)"
if [[ "$actual_commit" != "$base_commit" ]]; then
    echo "Expected upstream commit $base_commit, found $actual_commit" >&2
    exit 3
fi

if [[ -n "$(git -C "$target" status --porcelain)" ]]; then
    echo "Target checkout must be clean before installing the application." >&2
    exit 4
fi

git -C "$target" apply --check "$source_root/patches/ai-passport-integration.patch"
git -C "$target" apply "$source_root/patches/ai-passport-integration.patch"

mkdir -p "$target/main/fonts" "$target/tests" "$target/web/provision"
cp -R "$source_root/src/main/." "$target/main/"
cp -R "$source_root/tests/." "$target/tests/"
cp -R "$source_root/web/provision/." "$target/web/provision/"

echo "Home Assistant application installed into $target"
echo "Next: activate ESP-IDF 5.5.3, then run ./tools/validate.sh"
