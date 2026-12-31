#!/bin/sh
# Fails if two tracked paths differ only in letter case. Windows and macOS
# file systems do not tell them apart, so one checks out over the other and
# git am refuses a patch adding the second ("already exists in working
# directory"): gx2_surface.h beside GX2_Surface.h did that.
cd "$(dirname "$0")/.." || exit 2
found=$(git ls-files | awk '{ l = tolower($0); if (l in seen) print seen[l] "  " $0; else seen[l] = $0 }')
if [ -n "$found" ]; then
	echo "paths that differ only in case:"
	printf '%s\n' "$found"
	exit 1
fi
echo "no two paths differ only in case"
