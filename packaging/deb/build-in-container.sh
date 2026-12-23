#!/usr/bin/env bash
# Builds the KinectV2Studio .deb inside a Debian/Ubuntu container.
# Run through packaging/deb/build.sh, which mounts the source at /src and the output dir at /out.
#
# Neither Debian nor Ubuntu packages libfreenect2, so it is built from source (same patches as
# flake.nix) and shipped privately in /usr/lib/kinectv2studio, found through the binaries' RPATH.
set -euo pipefail

: "${VERSION:?VERSION not set}"
APP_VERSION="$VERSION"
: "${DEB_REVISION:=1}"
FREENECT2_VERSION=0.2.1
PKG=kinectv2studio
PRIVLIB=/usr/lib/$PKG

. /etc/os-release   # note: sets VERSION, hence APP_VERSION
DIST_TAG="${ID}${VERSION_ID}"                       # debian12, ubuntu24.04
ARCH="$(dpkg --print-architecture)"
DEB_VERSION="${APP_VERSION}-${DEB_REVISION}~${DIST_TAG}"

export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends \
  build-essential cmake ninja-build pkg-config git ca-certificates curl file dpkg-dev \
  libusb-1.0-0-dev libturbojpeg0-dev libjpeg-dev libglfw3-dev libgl-dev \
  ocl-icd-opencl-dev opencl-headers libva-dev \
  libopencv-dev >/dev/null

WORK=/tmp/work
STAGE=$WORK/stage
rm -rf "$WORK" && mkdir -p "$WORK" "$STAGE"

# ---- libfreenect2 -----------------------------------------------------------------------------
echo ">> building libfreenect2 $FREENECT2_VERSION"
curl -fsSL "https://github.com/OpenKinect/libfreenect2/archive/refs/tags/v${FREENECT2_VERSION}.tar.gz" \
  | tar -xz -C "$WORK"
F2SRC=$WORK/libfreenect2-$FREENECT2_VERSION
sed -i 's/CMAKE_MINIMUM_REQUIRED(VERSION 2.8.12.1)/CMAKE_MINIMUM_REQUIRED(VERSION 3.10)/' \
  "$F2SRC/CMakeLists.txt" "$F2SRC/examples/CMakeLists.txt"
for f in "$F2SRC/src/opencl_depth_packet_processor.cpp" "$F2SRC/src/opencl_kde_depth_packet_processor.cpp"; do
  sed -i 's/^    const int CL_ICDL_VERSION = 2;$/#ifndef CL_ICDL_VERSION\n    const int CL_ICDL_VERSION = 2;\n#endif/' "$f"
done

F2PREFIX=$WORK/freenect2
cmake -S "$F2SRC" -B "$WORK/f2build" -G Ninja -Wno-dev \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$F2PREFIX" \
  -DENABLE_CXX11=ON -DENABLE_OPENGL=ON -DENABLE_OPENCL=ON -DENABLE_VAAPI=ON \
  -DENABLE_CUDA=OFF -DENABLE_TEGRAJPEG=OFF -DBUILD_OPENNI2_DRIVER=OFF -DBUILD_EXAMPLES=OFF >/dev/null
cmake --build "$WORK/f2build" >/dev/null
cmake --install "$WORK/f2build" >/dev/null

# ---- KinectV2Studio ---------------------------------------------------------------------------
echo ">> building KinectV2Studio $APP_VERSION"
cp -a /src "$WORK/app-src"
rm -rf "$WORK/app-src/build" "$WORK/app-src/result"
PKG_CONFIG_PATH="$F2PREFIX/lib/pkgconfig" cmake -S "$WORK/app-src" -B "$WORK/app-build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr \
  -DCMAKE_INSTALL_RPATH="$PRIVLIB" \
  -DCMAKE_BUILD_RPATH="$F2PREFIX/lib" >/dev/null
cmake --build "$WORK/app-build" >/dev/null
echo ">> running tests"
ctest --test-dir "$WORK/app-build" --output-on-failure

# ---- stage the package tree -------------------------------------------------------------------
DESTDIR="$STAGE" cmake --install "$WORK/app-build" >/dev/null
strip --strip-unneeded "$STAGE/usr/bin/"*

install -d "$STAGE$PRIVLIB"
cp -a "$F2PREFIX"/lib/libfreenect2.so.* "$STAGE$PRIVLIB/"
strip --strip-unneeded "$STAGE$PRIVLIB"/libfreenect2.so.*.*

# udev rules: user access to the sensor without root.
install -Dm644 "$F2SRC/platform/linux/udev/90-kinect2.rules" "$STAGE/usr/lib/udev/rules.d/90-kinect2.rules"
# The sensor drops frames with the kernel's default 16 MB usbfs buffer; raise it at boot.
install -Dm644 /dev/stdin "$STAGE/usr/lib/tmpfiles.d/$PKG.conf" <<'EOF'
# KinectV2Studio: the Kinect v2 needs a larger usbfs buffer than the default 16 MB.
w /sys/module/usbcore/parameters/usbfs_memory_mb - - - - 1000
EOF

install -Dm644 /dev/stdin "$STAGE/usr/share/applications/$PKG.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=KinectV2 Studio
Comment=View, record and export Kinect v2 colour, depth and IR streams
Exec=kinect_viewer
Terminal=false
Categories=Graphics;Video;
EOF

DOC=$STAGE/usr/share/doc/$PKG
install -d "$DOC"
cp "$WORK/app-src/README.md" "$WORK/app-src"/docs/*.md "$DOC/"
cat > "$DOC/copyright" <<EOF
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: KinectV2Studio
Source: https://github.com/kadirkun/KinectV2Studio

Files: usr/lib/$PKG/libfreenect2.so.*  usr/lib/udev/rules.d/90-kinect2.rules
Copyright: libfreenect2 contributors (https://github.com/OpenKinect/libfreenect2)
License: Apache-2.0 or GPL-2
 Bundled, unmodified apart from build fixes, version $FREENECT2_VERSION.
 See /usr/share/common-licenses/Apache-2.0 and /usr/share/common-licenses/GPL-2.

Files: *
Copyright: KinectV2Studio authors
License: see https://github.com/kadirkun/KinectV2Studio
EOF

# ---- control files ----------------------------------------------------------------------------
# Work out Depends from the ELF files, skipping the bundled libfreenect2.
mkdir -p "$WORK/shlib/debian"
printf 'Source: %s\n\nPackage: %s\nArchitecture: any\n' "$PKG" "$PKG" > "$WORK/shlib/debian/control"
DEPENDS=$(cd "$WORK/shlib" && dpkg-shlibdeps -O --ignore-missing-info -l"$STAGE$PRIVLIB" \
  "$STAGE"/usr/bin/* "$STAGE$PRIVLIB"/libfreenect2.so.*.*.* \
  | sed -n 's/^shlibs:Depends=//p')

install -d "$STAGE/DEBIAN"
cat > "$STAGE/DEBIAN/control" <<EOF
Package: $PKG
Version: $DEB_VERSION
Architecture: $ARCH
Maintainer: KinectV2Studio <https://github.com/kadirkun/KinectV2Studio/issues>
Installed-Size: $(du -sk "$STAGE" --exclude=DEBIAN | cut -f1)
Depends: $DEPENDS
Recommends: ocl-icd-libopencl1
Section: graphics
Priority: optional
Homepage: https://github.com/kadirkun/KinectV2Studio
Description: Viewer, recorder and dataset exporter for the Kinect v2 sensor
 kinect_viewer shows the live colour, depth, IR and registered streams of a
 Kinect v2 (Xbox One / Kinect for Windows v2) and a 3D point cloud, records
 sessions to disk, plays them back and saves point clouds as PLY.
 kvs_export converts a recording into a TUM RGB-D or Open3D/Redwood dataset.
 .
 Ships its own build of libfreenect2 $FREENECT2_VERSION, udev rules for
 non-root access and a tmpfiles.d entry raising the usbfs buffer to 1000 MB.
EOF

cat > "$STAGE/DEBIAN/postinst" <<EOF
#!/bin/sh
set -e
if [ "\$1" = configure ]; then
  if command -v udevadm >/dev/null 2>&1; then
    udevadm control --reload-rules 2>/dev/null || true
    udevadm trigger --subsystem-match=usb --attr-match=idVendor=045e 2>/dev/null || true
  fi
  if command -v systemd-tmpfiles >/dev/null 2>&1; then
    systemd-tmpfiles --create /usr/lib/tmpfiles.d/$PKG.conf 2>/dev/null || true
  fi
fi
exit 0
EOF
cat > "$STAGE/DEBIAN/postrm" <<'EOF'
#!/bin/sh
set -e
if command -v udevadm >/dev/null 2>&1; then
  udevadm control --reload-rules 2>/dev/null || true
fi
exit 0
EOF
chmod 755 "$STAGE/DEBIAN/postinst" "$STAGE/DEBIAN/postrm"

OUT="/out/${PKG}_${DEB_VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group -Zxz --build "$STAGE" "$OUT" >/dev/null
echo ">> built $OUT"
dpkg-deb --info "$OUT" | sed -n '/Package:/,/Description:/p'
