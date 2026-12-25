#!/usr/bin/env bash

set -euo pipefail

usage() {
    cat <<EOF
Usage: $(basename "$0") [OPTION]

Package asset directories into bundles.

Options:
    (no arg) | --all    Pack both boot.bundle and external.bundle (default)
    --boot              Pack only boot.bundle   (from bootassets/)
    --external          Pack only external.bundle (from externalassets/)
    -h, --help          Show this help message
EOF
}

pack_boot() {
    echo "==> Packing bootassets/ -> boot.bundle"
    (cd bootassets && zip -9 -r ../boot.bundle .)
}

pack_external() {
    echo "==> Packing externalassets/ -> external.bundle"
    (cd externalassets && zip -9 -r ../external.bundle .)
}

# --- argument parsing ---
if [[ $# -gt 1 ]]; then
    usage >&2
    echo "Error: at most one option expected." >&2
    exit 1
fi

arg="${1:-}"

case "$arg" in
    ""|--all)
        pack_boot
        pack_external
        ;;
    --boot)
        pack_boot
        ;;
    --external)
        pack_external
        ;;
    -h|--help)
        usage
        exit 0
        ;;
    *)
        usage >&2
        echo "Error: unknown option: $arg" >&2
        exit 1
        ;;
esac

echo "==> Done."