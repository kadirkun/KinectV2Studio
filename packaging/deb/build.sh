#!/usr/bin/env bash
# Build .deb packages for Debian/Ubuntu in Docker containers.
#
#   packaging/deb/build.sh                      # Debian 12 and Ubuntu 24.04
#   packaging/deb/build.sh ubuntu:22.04         # any apt-based image
#   VERSION=0.2.0 packaging/deb/build.sh
#
# Packages land in dist/. Each distro needs its own .deb, because library package names
# (OpenCV, GLFW, ...) differ between releases.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
VERSION="${VERSION:-$(sed -n '/pname = "kinect-viewer"/{n;s/.*version = "\([^"]*\)".*/\1/p}' "$ROOT/flake.nix")}"
VERSION="${VERSION:-0.1.0}"
IMAGES=("$@")
[ ${#IMAGES[@]} -gt 0 ] || IMAGES=(debian:bookworm ubuntu:24.04)

mkdir -p "$ROOT/dist"
for img in "${IMAGES[@]}"; do
  echo "==== $img (version $VERSION)"
  docker run --rm \
    -e VERSION="$VERSION" -e TRACE="${TRACE:-}" -e DEB_REVISION="${DEB_REVISION:-1}" \
    -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" \
    -v "$ROOT:/src:ro" -v "$ROOT/dist:/out" \
    "$img" bash -c 'bash ${TRACE:+-x} /src/packaging/deb/build-in-container.sh && chown -R "$HOST_UID:$HOST_GID" /out'
done
ls -l "$ROOT/dist"/*.deb
