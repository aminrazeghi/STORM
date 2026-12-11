#!/usr/bin/env bash
# Packages the bundle package-linux.sh assembled (its AppDir: STORM with Qt, VTK, OpenCASCADE,
# OpenFOAM and Open MPI) as distribution packages: a .deb (Debian, Ubuntu), an .rpm (Fedora,
# openSUSE, RHEL and their kin) and a .pkg.tar.zst (Arch). Each installs the bundle as it is in
# /opt/storm, with the command storm, the desktop entry, the icons and the .storm file type in
# /usr; the shipped OpenFOAM stays STORM's own, in /opt/storm/usr/openfoam, and does not touch an
# OpenFOAM the system has.
#
#   packaging/package-native.sh [--appdir DIR] [--output DIR] [--no-deb] [--no-rpm] [--no-pacman]
#
# --appdir defaults to dist/work/AppDir, where package-linux.sh leaves it. Needs dpkg-deb and
# dpkg (deb), rpmbuild (rpm, Debian/Ubuntu: apt install rpm), bsdtar and zstd (pacman), and
# objdump. The packages declare what the bundle takes from the system (glibc, the C++ runtime,
# OpenGL, X11/Wayland, fonts, D-Bus, GLib): the deb by the build system's packages of those
# libraries, the rpm by their sonames, the Arch package by Arch's names for them.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PKG_NAME="storm"
APP_NAME="STORM"
APP_BIN="appSTORM"
PREFIX="/opt/storm"
APPDIR="$ROOT/dist/work/AppDir"
OUT_DIR="$ROOT/dist"
MAKE_DEB=1
MAKE_RPM=1
MAKE_PACMAN=1
SUMMARY="Desktop GUI for OpenFOAM simulations, with OpenFOAM and MPI included"
DESCRIPTION="STORM (Simulation Toolkit for OpenFOAM Runs and Monitoring) configures, meshes, runs, monitors and
visualizes OpenFOAM CFD simulations. It ships its own OpenFOAM (ESI-OpenCFD), Open MPI, Qt, VTK and
OpenCASCADE in $PREFIX."
URL="https://github.com/aminrazeghi/STORM"
LICENSE_SPDX="(MIT OR Apache-2.0) AND GPL-3.0-or-later AND LGPL-3.0-only AND LGPL-2.1-only AND BSD-3-Clause"
MAINTAINER="STORM <noreply@users.noreply.github.com>"

log()  { printf '\033[1;36m==>\033[0m %s\n' "$*"; }
info() { printf '    %s\n' "$*"; }
die()  { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }
usage() { sed -n '2,15p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }

while [ $# -gt 0 ]; do
    case "$1" in
        --appdir) APPDIR="$(realpath -m "$2")"; shift ;;
        --output) OUT_DIR="$(realpath -m "$2")"; shift ;;
        --no-deb) MAKE_DEB=0 ;;
        --no-rpm) MAKE_RPM=0 ;;
        --no-pacman) MAKE_PACMAN=0 ;;
        -h|--help) usage 0 ;;
        *) printf 'unknown option: %s\n\n' "$1" >&2; usage 1 ;;
    esac
    shift
done

[ -x "$APPDIR/AppRun" ] && [ -x "$APPDIR/usr/bin/$APP_BIN" ] || die "no bundle in $APPDIR (run packaging/package-linux.sh first)"
tools=(objdump file realpath)
[ "$MAKE_DEB" -eq 1 ] && tools+=(dpkg-deb dpkg ldconfig)
[ "$MAKE_RPM" -eq 1 ] && tools+=(rpmbuild)
[ "$MAKE_PACMAN" -eq 1 ] && tools+=(bsdtar zstd)
for tool in "${tools[@]}"; do
    command -v "$tool" >/dev/null || die "missing tool: $tool"
done

VERSION="$(sed -n 's/.*readonly property string version: "\([^"]*\)".*/\1/p' "$ROOT/qml/AboutDialog.qml")"
[ -n "$VERSION" ] || die "cannot read the version from qml/AboutDialog.qml"
# Packages' versions cannot hold "-": 0.2.0-rc1 is 0.2.0~rc1, which sorts before 0.2.0 in dpkg,
# rpm and pacman alike
PKG_VERSION="${VERSION//-/\~}"
mkdir -p "$OUT_DIR"
WORK="$(mktemp -d "$OUT_DIR/.native.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

# ---------------------------------------------------------------------------------------------
# The installed tree: the bundle in /opt/storm (hard links, not copies, where the file system
# allows), and what the desktop needs in /usr
log "$APP_NAME $VERSION: staging the bundle in $PREFIX"
STAGE="$WORK/root"
mkdir -p "$STAGE$PREFIX"
cp -al "$APPDIR/." "$STAGE$PREFIX/" 2>/dev/null || cp -a "$APPDIR/." "$STAGE$PREFIX/"
# The AppImage's own desktop entry and icon at the bundle's top have no use here
rm -f "$STAGE$PREFIX/$PKG_NAME.desktop" "$STAGE$PREFIX/$PKG_NAME.png" "$STAGE$PREFIX/.DirIcon"
mkdir -p "$STAGE/usr/bin" "$STAGE/usr/share/applications" "$STAGE/usr/share/icons/hicolor/256x256/apps" \
    "$STAGE/usr/share/icons/hicolor/256x256/mimetypes" "$STAGE/usr/share/mime/packages" "$STAGE/usr/share/licenses"
# AppRun follows the link to find the bundle, and is what a .storm file opens (STORM_LAUNCHER)
ln -s "$PREFIX/AppRun" "$STAGE/usr/bin/$PKG_NAME"
cat > "$STAGE/usr/share/applications/$PKG_NAME.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=$APP_NAME
Comment=Desktop GUI for OpenFOAM simulations
Exec=$PKG_NAME %f
Icon=$PKG_NAME
Categories=Science;Engineering;
MimeType=application/x-storm-project;
Terminal=false
EOF
cp "$ROOT/linux_build/STORM.png" "$STAGE/usr/share/icons/hicolor/256x256/apps/$PKG_NAME.png"
cp "$ROOT/linux_build/STORM.png" "$STAGE/usr/share/icons/hicolor/256x256/mimetypes/application-x-storm-project.png"
cp "$ROOT/linux_build/storm-project.xml" "$STAGE/usr/share/mime/packages/$PKG_NAME-project.xml"
ln -s "$PREFIX/usr/share/licenses" "$STAGE/usr/share/licenses/$PKG_NAME"
INSTALLED_SIZE_KB="$(du -sk --apparent-size "$STAGE" | cut -f1)"
info "$(find "$STAGE" -type f | wc -l) files, $((INSTALLED_SIZE_KB / 1024)) MB"

# ---------------------------------------------------------------------------------------------
# What the bundle takes from the system: every library its programs and libraries load that is
# not in the bundle (package-linux.sh has made sure these are only the host's: glibc, OpenGL, ...)
log "Finding the libraries the system provides"
mapfile -t elves < <(find "$STAGE$PREFIX" -type f \( -name '*.so' -o -name '*.so.*' -o -perm -u+x \) -print0 \
    | xargs -0 -r file -N --mime-type 2>/dev/null | sed -n 's/: *application\/x-\(sharedlib\|executable\|pie-executable\)$//p')
declare -A bundled=()
while IFS= read -r so; do bundled["$so"]=1; done < <(find "$STAGE$PREFIX" \( -name '*.so' -o -name '*.so.*' \) -printf '%f\n')
mapfile -t host_sonames < <(printf '%s\0' "${elves[@]}" | xargs -0 -r objdump -p 2>/dev/null \
    | awk '$1 == "NEEDED" { print $2 }' | sort -u)
system_sonames=()
for so in "${host_sonames[@]}"; do
    [ -n "${bundled[$so]:-}" ] || system_sonames+=("$so")
done
glibc_version="$(printf '%s\0' "${elves[@]}" | xargs -0 -r objdump -T 2>/dev/null | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1 | cut -d_ -f2)"
info "${#elves[@]} programs and libraries; from the system: ${system_sonames[*]}"
info "glibc $glibc_version or newer"

# ---------------------------------------------------------------------------------------------
if [ "$MAKE_DEB" -eq 1 ]; then
    DEB="$OUT_DIR/${PKG_NAME}_${PKG_VERSION}_amd64.deb"
    log "Creating $(basename "$DEB")"
    # Each system library by the package that has it here (the build system: Ubuntu 24.04 in CI,
    # so the packages run on it and newer)
    declare -A deb_packages=()
    for so in "${system_sonames[@]}"; do
        path="$(ldconfig -p | awk -v so="$so" '$1 == so && /x86-64/ { print $NF; exit }')"
        [ -n "$path" ] || die "$so is not installed on this system, so its package is not known"
        # dpkg records a library under /lib or /usr/lib, whichever its package installed it to
        resolved="$(readlink -f "$path")"
        package=""
        for candidate in "$resolved" "$path" "${resolved/#\/usr\/lib\//\/lib\/}" "${path/#\/lib\//\/usr\/lib\/}"; do
            package="$(dpkg -S "$candidate" 2>/dev/null | head -1 | cut -d: -f1)"
            [ -n "$package" ] && break
        done
        [ -n "$package" ] || package="$(dpkg -S "$(basename "$resolved")" 2>/dev/null | grep -m1 -E "/$(basename "$resolved" | sed 's/[.+]/\\&/g')\$" | cut -d: -f1)"
        [ -n "$package" ] || die "no package of this system has $path ($so)"
        deb_packages["$package"]=1
    done
    depends=""
    for package in $(printf '%s\n' "${!deb_packages[@]}" | sort); do
        [ "$package" = libc6 ] && package="libc6 (>= $glibc_version)"
        depends+="${depends:+, }$package"
    done
    DEBROOT="$WORK/deb"
    mkdir -p "$DEBROOT"
    cp -al "$STAGE/." "$DEBROOT/" 2>/dev/null || cp -a "$STAGE/." "$DEBROOT/"
    mkdir -p "$DEBROOT/DEBIAN" "$DEBROOT/usr/share/doc/$PKG_NAME"
    cat > "$DEBROOT/usr/share/doc/$PKG_NAME/copyright" <<EOF
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: $APP_NAME
Source: $URL

Files: *
License: MIT or Apache-2.0
Comment: STORM itself. It bundles OpenFOAM (GPL-3.0-or-later), Qt (LGPL-3.0), Open MPI, VTK
 (BSD-3-Clause), OpenCASCADE (LGPL-2.1 with an exception) and others; their license files and a
 summary are in $PREFIX/usr/share/licenses.
EOF
    description="$(sed 's/^/ /' <<<"$DESCRIPTION")"
    cat > "$DEBROOT/DEBIAN/control" <<EOF
Package: $PKG_NAME
Version: $PKG_VERSION
Architecture: amd64
Maintainer: $MAINTAINER
Installed-Size: $INSTALLED_SIZE_KB
Depends: $depends
Section: science
Priority: optional
Homepage: $URL
Description: $SUMMARY
$description
EOF
    dpkg-deb --root-owner-group -Zzstd -z19 --threads-max="$(nproc)" --build "$DEBROOT" "$DEB" >/dev/null 2>&1 \
        || dpkg-deb --root-owner-group -Zxz --build "$DEBROOT" "$DEB" >/dev/null
    info "depends: $depends"
    info "$(du -h "$DEB" | cut -f1)  $DEB"
fi

# ---------------------------------------------------------------------------------------------
if [ "$MAKE_RPM" -eq 1 ]; then
    RPM_VERSION="${PKG_VERSION}"
    RPM="$OUT_DIR/$PKG_NAME-$RPM_VERSION-1.x86_64.rpm"
    log "Creating $(basename "$RPM")"
    TOP="$WORK/rpm"
    mkdir -p "$TOP"/{BUILD,RPMS,SOURCES,SPECS,SRPMS,BUILDROOT}
    # By soname, which every rpm distribution's packages provide: libGL.so.1()(64bit), ...
    requires=""
    for so in "${system_sonames[@]}"; do requires+="Requires: $so()(64bit)"$'\n'; done
    requires+="Requires: libc.so.6(GLIBC_$glibc_version)(64bit)"
    cat > "$TOP/SPECS/$PKG_NAME.spec" <<EOF
# The bundle is installed as package-linux.sh assembled it: no stripping, no debug package, no
# build-id links, and no automatic requires or provides (its libraries are its own, not the
# system's to depend on)
%define debug_package %{nil}
%define __os_install_post %{nil}
%global _build_id_links none
%define _binary_payload w19T0.zstdio
%define _source_payload w19T0.zstdio

Name:           $PKG_NAME
Version:        $RPM_VERSION
Release:        1
Summary:        $SUMMARY
License:        $LICENSE_SPDX
URL:            $URL
BuildArch:      x86_64
AutoReqProv:    no
$requires

%description
$DESCRIPTION

%install
mkdir -p %{buildroot}
cp -al "$STAGE/." %{buildroot}/ 2>/dev/null || cp -a "$STAGE/." %{buildroot}/

%files
$PREFIX
/usr/bin/$PKG_NAME
/usr/share/applications/$PKG_NAME.desktop
/usr/share/icons/hicolor/256x256/apps/$PKG_NAME.png
/usr/share/icons/hicolor/256x256/mimetypes/application-x-storm-project.png
/usr/share/mime/packages/$PKG_NAME-project.xml
/usr/share/licenses/$PKG_NAME
EOF
    rpmbuild --quiet --define "_topdir $TOP" --define "_build_cpu x86_64" --target x86_64 -bb "$TOP/SPECS/$PKG_NAME.spec" >"$WORK/rpmbuild.log" 2>&1 \
        || { cat "$WORK/rpmbuild.log" >&2; die "rpmbuild failed"; }
    built="$(find "$TOP/RPMS" -name '*.rpm' | head -1)"
    [ -n "$built" ] || die "rpmbuild made no package"
    mv "$built" "$RPM"
    info "$(du -h "$RPM" | cut -f1)  $RPM"
fi

# ---------------------------------------------------------------------------------------------
if [ "$MAKE_PACMAN" -eq 1 ]; then
    PKG="$OUT_DIR/$PKG_NAME-$PKG_VERSION-1-x86_64.pkg.tar.zst"
    log "Creating $(basename "$PKG")"
    # Arch's package of each system library (Arch names them by project, not by soname)
    arch_package() {
        case "$1" in
            ld-linux-x86-64.so.*|libc.so.*|libm.so.*|libdl.so.*|libpthread.so.*|librt.so.*|libresolv.so.*|libutil.so.*|libanl.so.*|libnsl.so.*|libmvec.so.*|libBrokenLocale.so.*|libthread_db.so.*|libnss_*) echo glibc ;;
            libgcc_s.so.*|libstdc++.so.*) echo gcc-libs ;;
            libGL.so.*|libGLX.so.*|libEGL.so.*|libGLdispatch.so.*|libOpenGL.so.*|libGLESv2.so.*) echo libglvnd ;;
            libgbm.so.*|libglapi.so.*) echo mesa ;;
            libdrm.so.*) echo libdrm ;;
            libvulkan.so.*) echo vulkan-icd-loader ;;
            libX11.so.*|libX11-xcb.so.*) echo libx11 ;;
            libxcb*.so.*) echo libxcb ;;
            libXau.so.*) echo libxau ;;
            libXdmcp.so.*) echo libxdmcp ;;
            libXext.so.*) echo libxext ;;
            libXrender.so.*) echo libxrender ;;
            libXi.so.*) echo libxi ;;
            libXfixes.so.*) echo libxfixes ;;
            libSM.so.*) echo libsm ;;
            libICE.so.*) echo libice ;;
            libwayland-*.so.*) echo wayland ;;
            libxkbcommon-x11.so.*) echo libxkbcommon-x11 ;;
            libxkbcommon.so.*) echo libxkbcommon ;;
            libfontconfig.so.*) echo fontconfig ;;
            libfreetype.so.*) echo freetype2 ;;
            libharfbuzz*.so.*) echo harfbuzz ;;
            libgraphite2.so.*) echo graphite ;;
            libz.so.*) echo zlib ;;
            libdbus-1.so.*) echo dbus ;;
            libsystemd.so.*|libudev.so.*) echo systemd-libs ;;
            libglib-2.0.so.*|libgobject-2.0.so.*|libgio-2.0.so.*|libgmodule-2.0.so.*|libgthread-2.0.so.*) echo glib2 ;;
            libmount.so.*|libblkid.so.*|libuuid.so.*) echo util-linux-libs ;;
            libexpat.so.*) echo expat ;;
            libffi.so.*) echo libffi ;;
            libcap.so.*) echo libcap ;;
            libgpg-error.so.*) echo libgpg-error ;;
            libgcrypt.so.*) echo libgcrypt ;;
            *) return 1 ;;
        esac
    }
    declare -A arch_packages=()
    for so in "${system_sonames[@]}"; do
        package="$(arch_package "$so")" || die "no Arch package known for $so: add it to arch_package in ${BASH_SOURCE[0]}"
        arch_packages["$package"]=1
    done
    PKGROOT="$WORK/pacman"
    mkdir -p "$PKGROOT"
    cp -al "$STAGE/." "$PKGROOT/" 2>/dev/null || cp -a "$STAGE/." "$PKGROOT/"
    {
        echo "# Generated by packaging/package-native.sh"
        echo "pkgname = $PKG_NAME"
        echo "pkgbase = $PKG_NAME"
        echo "pkgver = $PKG_VERSION-1"
        echo "pkgdesc = $SUMMARY"
        echo "url = $URL"
        echo "builddate = $(date +%s)"
        echo "packager = $MAINTAINER"
        echo "size = $((INSTALLED_SIZE_KB * 1024))"
        echo "arch = x86_64"
        for license in MIT Apache-2.0 GPL-3.0-or-later LGPL-3.0-only LGPL-2.1-only BSD-3-Clause; do echo "license = $license"; done
        for package in $(printf '%s\n' "${!arch_packages[@]}" | sort); do
            [ "$package" = glibc ] && package="glibc>=$glibc_version"
            echo "depend = $package"
        done
    } > "$PKGROOT/.PKGINFO"
    # As makepkg writes them: .PKGINFO first, then .MTREE (the files' types, modes and checksums,
    # which pacman checks), owned by root
    (
        cd "$PKGROOT"
        LANG=C bsdtar -czf .MTREE --format=mtree --uid 0 --gid 0 \
            --options='!all,use-set,type,uid,gid,mode,time,size,md5,sha256,link' .PKGINFO usr opt
        LANG=C bsdtar -cf - --uid 0 --gid 0 --uname root --gname root .PKGINFO .MTREE usr opt \
            | zstd -q -T0 -19 -o "$PKG" -f
    )
    info "depends: $(grep '^depend' "$PKGROOT/.PKGINFO" | cut -d' ' -f3 | tr '\n' ' ')"
    info "$(du -h "$PKG" | cut -f1)  $PKG"
fi

log "Done"
