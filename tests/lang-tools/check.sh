#!/usr/bin/env bash
# Checks that the language tools built from source reproduce the committed
# language files. See Languages/README.md.
#
# usage: AFXRES=<path to afxres.h> tests/lang-tools/check.sh \
#            <SkinTranslate.exe> <SkinUpdate.exe>
#
# Works on a copy of Languages/ in a temporary directory, so the checkout stays
# the comparison base. The .xml files the tools write are CRLF, the .pot is LF,
# and a checkout may hold any of them as CRLF; CR is dropped before comparing,
# and for the .pot the POT-Creation-Date line too.
#
#   0. every .po has the reference lines (#:) of default-en.pot, and every
#      default-*.xml other than default-en.xml has a .po. A .po that was not
#      merged with the current .pot (update all po.cmd) fails here: its
#      references are positions that no longer match default-en.xml.
#   1. default-en.xml -> default-en.pot, compared with Languages/default-en.pot
#   2. default-en.xml + default-X.po -> default-X.xml, compared with
#      Languages/default-X.xml, for every .po
#   3. SkinUpdate runs as Languages/update skin.cmd runs it, with the afxres.h
#      named by $AFXRES. It must exit 0, write its output, and log no
#      "Error:" and no "Unknown ID". The output is not compared: it is the
#      new default-en.xml that a developer reviews.
set -u
shopt -s nullglob

if [ $# -ne 2 ]; then
	echo "usage: $0 <SkinTranslate.exe> <SkinUpdate.exe>" >&2
	exit 2
fi

root=$(cd "$(dirname "$0")/../.." && pwd)
translate=$(realpath "$1")
update=$(realpath "$2")
for f in "$translate" "$update"; do
	[ -f "$f" ] || { echo "missing program: $f" >&2; exit 2; }
done

afxres=${AFXRES:-}
[ -f "$afxres" ] || { echo "set AFXRES to the path of afxres.h" >&2; exit 2; }

pos=("$root"/Languages/default-*.po)
[ ${#pos[@]} -gt 0 ] || { echo "FAIL: no default-*.po in $root/Languages" >&2; exit 1; }

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir "$work/Languages" "$work/shareaza"
cp "$root"/Languages/default-* "$work/Languages/"
cp "$root/shareaza/resource.h" "$root/shareaza/Shareaza.rc" "$work/shareaza/"
cd "$work/Languages" || exit 2

failed=()
norm() { tr -d '\r' < "$1" | grep -v '^"POT-Creation-Date:'; }
# The reference tokens of the entries that are not obsolete (#~). msgmerge may
# wrap them over several #: lines, so compare tokens, not lines.
refs() {
	tr -d '\r' < "$1" | awk 'BEGIN { RS = ""; FS = "\n" }
		{ for (i = 1; i <= NF; i++) if ($i ~ /^#~/) next
		  for (i = 1; i <= NF; i++) if ($i ~ /^#:/) {
			n = split($i, t, " "); for (j = 2; j <= n; j++) print t[j] } }' | sort -u
}

# 0. the .po files are merged, and no .xml lacks its .po
for po in "${pos[@]}"; do
	if ! diff -q <(refs "$po") <(refs "$root/Languages/default-en.pot") > /dev/null; then
		failed+=("$(basename "$po") has other references than default-en.pot: run update all po.cmd")
	fi
done
for xml in "$root"/Languages/default-*.xml; do
	name=$(basename "$xml" .xml)
	case $name in default-en | default-en-updated) continue ;; esac
	[ -f "$root/Languages/$name.po" ] || failed+=("$name.xml has no $name.po")
done

# 1. the template
if ! "$translate" default-en.xml generated.pot > generated.pot.log 2>&1; then
	failed+=("default-en.pot: SkinTranslate failed")
elif ! diff -q <(norm generated.pot) <(norm "$root/Languages/default-en.pot") > /dev/null; then
	failed+=("default-en.pot differs from what default-en.xml produces")
	diff <(norm "$root/Languages/default-en.pot") <(norm generated.pot) | head -20
fi

# 2. every translation
mkdir out
for po in default-*.po; do
	name=${po%.po}
	if ! "$translate" default-en.xml "$po" "out/$name.xml" > "out/$name.log" 2>&1; then
		failed+=("$name.xml: SkinTranslate failed on $po")
	elif ! diff -q <(tr -d '\r' < "out/$name.xml") <(tr -d '\r' < "$root/Languages/$name.xml") > /dev/null; then
		failed+=("$name.xml differs from what $po produces")
		diff <(tr -d '\r' < "$root/Languages/$name.xml") <(tr -d '\r' < "out/$name.xml") | head -20
	fi
done

# 3. SkinUpdate smoke run
cp "$afxres" ../shareaza/afxres.h
if ! "$update" ../shareaza/resource.h ../shareaza/afxres.h ../shareaza/Shareaza.rc default-en-updated.xml > SkinUpdate.log 2>&1; then
	failed+=("SkinUpdate exited with an error")
	tail -5 SkinUpdate.log
elif [ ! -s default-en-updated.xml ]; then
	failed+=("SkinUpdate wrote no default-en-updated.xml")
elif grep -qE '^Error:|Unknown ID' SkinUpdate.log; then
	failed+=("SkinUpdate logged errors or unknown IDs")
	grep -E '^Error:|Unknown ID' SkinUpdate.log | head -5
fi

echo "checked ${#pos[@]} .po files, default-en.pot, the .xml files and SkinUpdate"
if [ ${#failed[@]} -gt 0 ]; then
	echo "FAIL: ${#failed[@]} problem(s):"
	printf '  %s\n' "${failed[@]}"
	exit 1
fi
echo "PASS"
