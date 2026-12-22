#!/bin/sh
# Downloads the VirtualDJ 8 plugin SDK headers into sdk/, after checking the
# archive against its known SHA-256. POSIX sh: macOS (Intel and Apple
# silicon) and Linux; needs curl, and unzip or python3. Same steps as
# fetch-sdk.ps1.
# The headers are (c) Atomix Productions and are not committed to this
# repository.
#   --force  download again even if the headers are already there
set -eu

url='https://www.virtualdj.com/developers/VirtualDJ8_SDK_20211003.zip'
sha256='77c23717509838f518d3176b088b97e8242ce357c2d78ce851d70386ae9f341e'
headers='vdjPlugin8.h vdjDsp8.h vdjVideo8.h'
sdk_dir=$(cd "$(dirname "$0")/.." && pwd)/sdk

force=0
case "${1:-}" in
    --force) force=1 ;;
    '') ;;
    *) echo "usage: $0 [--force]" >&2; exit 2 ;;
esac

if [ "$force" = 0 ]; then
    missing=0
    for header in $headers; do
        [ -f "$sdk_dir/$header" ] || missing=1
    done
    if [ "$missing" = 0 ]; then
        echo "SDK headers are already in $sdk_dir (--force downloads them again)."
        exit 0
    fi
fi

work=$(mktemp -d "${TMPDIR:-/tmp}/vdj-sdk.XXXXXX")
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM

command -v curl >/dev/null 2>&1 || { echo "Needs curl." >&2; exit 1; }
zip="$work/sdk.zip"
curl -fsSL --proto '=https' --tlsv1.2 -o "$zip" "$url"

if command -v sha256sum >/dev/null 2>&1; then
    actual=$(sha256sum "$zip" | cut -d ' ' -f 1)
else
    actual=$(shasum -a 256 "$zip" | cut -d ' ' -f 1)
fi
if [ "$actual" != "$sha256" ]; then
    echo "SDK archive checksum mismatch: expected $sha256, got $actual" >&2
    exit 1
fi

if command -v unzip >/dev/null 2>&1; then
    unzip -q "$zip" -d "$work/files"
elif command -v python3 >/dev/null 2>&1; then
    python3 -I -m zipfile -e "$zip" "$work/files"
else
    echo "Needs unzip or python3 to extract the SDK archive." >&2
    exit 1
fi
# Only the known headers, nothing else from the archive.
mkdir -p "$sdk_dir"
for header in $headers; do
    cp "$work/files/$header" "$sdk_dir/$header"
    echo "SDK header: $header"
done
