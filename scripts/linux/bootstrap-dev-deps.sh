#!/usr/bin/env bash
# User-space toolchain for machines where apt cannot install packages.
# Downloads a conda compiler/CMake/Ninja and extracts Ubuntu -dev packages
# (headers and CMake config) next to the system Qt 6 runtime libraries.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
DEPS="$ROOT/.deps"
ENV="$DEPS/env"
STAGE="$DEPS/root"
DEBS="$DEPS/debs"
mkdir -p "$DEPS" "$DEBS" "$STAGE"

if [[ ! -x "$DEPS/micromamba" ]]; then
  echo "Downloading micromamba..."
  curl -fsSL "https://micro.mamba.pm/api/micromamba/linux-64/latest" | tar -xj -C "$DEPS" --strip-components=1 bin/micromamba
  chmod +x "$DEPS/micromamba"
fi

if [[ ! -x "$ENV/bin/g++" && ! -x "$ENV/bin/x86_64-conda-linux-gnu-g++" ]]; then
  echo "Creating compiler environment..."
  "$DEPS/micromamba" create -y -p "$ENV" -c conda-forge --override-channels \
    cmake ninja gxx_linux-64 gcc_linux-64 pkg-config
fi

PACKAGES=(
  qt6-base-dev
  qt6-base-dev-tools
  qt6-declarative-dev
  qt6-declarative-dev-tools
  qt6-shadertools-dev
  qt6-svg-dev
  qt6-wayland-dev
  qt6-websockets-dev
  qt6-tools-dev
  libgl-dev
  libglx-dev
  libopengl-dev
  zlib1g-dev
  libpulse-dev
  libpipewire-0.3-dev
  libsecret-1-dev
  libglib2.0-dev
  liblayershellqtinterface-dev
  qml6-module-org-kde-layershell
)

echo "Resolving development package dependencies..."
mapfile -t ALL_PKGS < <(
  apt-cache depends --recurse --no-recommends --no-suggests --no-conflicts \
    --no-breaks --no-replaces --no-enhances "${PACKAGES[@]}" \
    | grep -E '^[a-zA-Z0-9]' | sed 's/:.*//' | sort -u
)

cd "$DEBS"
for pkg in "${ALL_PKGS[@]}"; do
  if compgen -G "${pkg}_*.deb" > /dev/null; then
    continue
  fi
  apt-get download "$pkg" >/dev/null || echo "warning: could not download $pkg" >&2
done

echo "Extracting development files..."
for deb in "$DEBS"/*.deb; do
  dpkg-deb -x "$deb" "$STAGE"
done

# Point unversioned library symlinks at the system runtime libraries when the
# extracted -dev package does not contain the versioned shared object.
while IFS= read -r -d '' link; do
  target="$(readlink "$link")"
  if [[ "$target" != /* && ! -e "$(dirname "$link")/$target" ]]; then
    base="$(basename "$target")"
    for candidate in "/usr/lib/x86_64-linux-gnu/$base" "/lib/x86_64-linux-gnu/$base"; do
      if [[ -e "$candidate" ]]; then
        ln -sfn "$candidate" "$link"
        break
      fi
    done
  fi
done < <(find "$STAGE/usr/lib" -type l -print0 2>/dev/null || true)

echo "Toolchain ready."
echo "  compiler: $ENV"
echo "  headers:  $STAGE"
