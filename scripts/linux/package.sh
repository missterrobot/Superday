#!/usr/bin/env bash
# Build one user-local installer from a CPU application and its optional GPU helper.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
app=${1:-"$root/builds/linux-userspace/src/superday"}
helper=${2:-"$root/builds/linux-accelerator/superday-accelerator"}
out=${3:-"$root/builds/Superday-Linux-x86_64.run"}
app=$(realpath "$app")
helper=$(realpath "$helper")
command -v readelf >/dev/null
for binary in "$app" "$helper"; do
    [[ -x "$binary" ]] && file -L "$binary" | grep -q 'ELF 64-bit.*x86-64' || {
        echo "Expected a native Linux x64 executable at $binary" >&2
        exit 1
    }
done
dependencies=$(readelf -d "$app")
if grep -Ei 'NEEDED.*(vulkan|cuda|cublas)' <<< "$dependencies" >/dev/null; then
    echo "The main application must start without GPU libraries." >&2
    exit 1
fi
[[ $(basename "$app") == superday && $(basename "$helper") == superday-accelerator ]]
mkdir -p "$(dirname "$out")"
out=$(realpath -m "$out")
cat > "$out" <<'INSTALL'
#!/usr/bin/env bash
set -euo pipefail
case ${1:-} in
    --cpu-only|'') ;;
    *) echo "Usage: $0 [--cpu-only]"; exit 2 ;;
esac
base="$HOME/.local"
dest="$base/opt/superday"
icons="$base/share/icons/hicolor/512x512/apps"
mkdir -p "$dest" "$base/bin" "$base/share/applications" "$icons"
line=$(awk '/^__SUPERDAY_ARCHIVE__$/ {print NR+1; exit}' "$0")
stage=$(mktemp -d "$dest/.install-XXXXXXXX")
trap 'rm -f "$stage"/{superday,superday-accelerator,superday.png,THIRD_PARTY_LICENSES.md,LICENSE}; rmdir "$stage"' EXIT
tail -n +"$line" "$0" | tar -xz -C "$stage" --no-same-owner
for name in superday THIRD_PARTY_LICENSES.md LICENSE; do
    mv -f "$stage/$name" "$dest/$name"
done
if [[ ${1:-} == --cpu-only ]]; then
    rm -f "$dest/superday-accelerator"
else
    mv -f "$stage/superday-accelerator" "$dest/superday-accelerator"
fi
ln -sfn "$dest/superday" "$base/bin/superday"
mv -f "$stage/superday.png" "$icons/superday.png"
cat > "$base/share/applications/superday.desktop" <<DESKTOP
[Desktop Entry]
Name=Superday
Type=Application
Exec="$dest/superday"
Icon=superday
Terminal=false
Categories=Office;
DESKTOP
echo "Installed $dest/superday"
exit 0
__SUPERDAY_ARCHIVE__
INSTALL
tar -czf - -C "$(dirname "$app")" superday -C "$(dirname "$helper")" superday-accelerator \
    -C "$root/assets" superday.png -C "$root" THIRD_PARTY_LICENSES.md -C "$root/.deps/src/whisper.cpp" LICENSE >> "$out"
chmod +x "$out"
echo "$out"
