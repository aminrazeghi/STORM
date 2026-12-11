#!/usr/bin/env bash
# Installs what packaging/package-linux.sh needs on Ubuntu 24.04 (used by the GitHub workflow,
# and runnable in an ubuntu:24.04 container to reproduce it):
#
#   - build tools and the X11/Wayland/OpenGL runtime libraries Qt's plugins link against
#   - OpenFOAM from OpenCFD's apt repository (into /usr/lib/openfoam)
#   - Qt from the official binaries (aqtinstall), into $DEPS_DIR/Qt
#   - VTK built from source with only the modules the app uses, into $DEPS_DIR/vtk
#   - OpenCASCADE built from source without visualization's external libraries, into
#     $DEPS_DIR/occt: STEP import and fluidx (the fluid domain) need 7.8 or newer, and
#     Ubuntu 24.04 has 7.6
#   - a relocatable Open MPI (packaging/build-openmpi.sh), into $DEPS_DIR/openmpi
#
# Qt, VTK, OpenCASCADE and Open MPI are skipped when already present in $DEPS_DIR, so that directory
# can be cached.
# Environment: QT_VERSION, VTK_VERSION, OCCT_VERSION, OPENFOAM_VERSION, OPENMPI_VERSION, DEPS_DIR
# (defaults below);
# QT_BASE: a Qt mirror for aqt (e.g. https://mirrors.ocf.berkeley.edu/qt/) instead of the redirector.
# Prints the variables package-linux.sh needs and, on GitHub Actions, adds them to $GITHUB_ENV.
set -euo pipefail

QT_VERSION="${QT_VERSION:-6.10.2}"
VTK_VERSION="${VTK_VERSION:-9.6.2}"
OCCT_VERSION="${OCCT_VERSION:-7.9.3}"
OPENFOAM_VERSION="${OPENFOAM_VERSION:-2606}"
OPENMPI_VERSION="${OPENMPI_VERSION:-5.0.10}"
DEPS_DIR="${DEPS_DIR:-$HOME/deps}"

log() { printf '\033[1;36m==>\033[0m %s\n' "$*"; }
SUDO=""; [ "$(id -u)" -eq 0 ] || SUDO="sudo"
export DEBIAN_FRONTEND=noninteractive

# ---------------------------------------------------------------------------------------------
log "Distribution packages"
$SUDO apt-get update -q
$SUDO apt-get install -y -q --no-install-recommends \
    build-essential cmake ninja-build git curl ca-certificates gnupg file patchelf binutils \
    python3 python3-venv \
    bzip2 zlib1g-dev \
    libgl-dev libegl-dev libglx-dev libopengl-dev libvulkan-dev \
    libfontconfig1 libfreetype6 libdbus-1-3 libglib2.0-0t64 \
    libx11-6 libx11-xcb1 libxext6 libxrender1 libxi6 libsm6 libice6 libxkbcommon0 libxkbcommon-x11-0 \
    libxcb1 libxcb-cursor0 libxcb-glx0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-randr0 \
    libxcb-render0 libxcb-render-util0 libxcb-shape0 libxcb-shm0 libxcb-sync1 libxcb-xfixes0 \
    libxcb-xinerama0 libxcb-xkb1 libxcb-util1 \
    libwayland-client0 libwayland-cursor0 libwayland-egl1

# ---------------------------------------------------------------------------------------------
log "OpenFOAM v$OPENFOAM_VERSION (OpenCFD repository)"
if [ ! -f "/usr/lib/openfoam/openfoam$OPENFOAM_VERSION/etc/bashrc" ]; then
    curl -fsSL --retry 5 --retry-delay 10 https://dl.openfoam.com/add-debian-repo.sh | $SUDO bash
    # The repository redirects each package to a SourceForge mirror, which now and then
    # answers a runner with a small page in place of the package ("File has unexpected
    # size ... Mirror sync in progress?"). Another try, a little later, usually reaches a
    # good mirror: up to five, the downloaded parts cleared in between.
    installed=""
    for attempt in 1 2 3 4 5; do
        if $SUDO apt-get install -y -q -o Acquire::Retries=3 "openfoam$OPENFOAM_VERSION"; then
            installed=yes
            break
        fi
        echo "OpenFOAM's packages could not be downloaded (attempt $attempt of 5); trying again" >&2
        $SUDO apt-get clean
        sleep $((attempt * 30))
        $SUDO apt-get update -q || true
    done
    [ -n "$installed" ] || { echo "OpenFOAM v$OPENFOAM_VERSION could not be installed from OpenCFD's repository" >&2; exit 1; }
fi

# ---------------------------------------------------------------------------------------------
QT_PREFIX="$DEPS_DIR/Qt/$QT_VERSION/gcc_64"
log "Qt $QT_VERSION"
if [ ! -x "$QT_PREFIX/bin/qtpaths" ]; then
    python3 -m venv "$DEPS_DIR/aqt"
    "$DEPS_DIR/aqt/bin/pip" install -q aqtinstall
    # Qt's mirrors time out now and then: retry (aqt skips nothing, so each try starts over).
    for attempt in 1 2 3; do
        "$DEPS_DIR/aqt/bin/aqt" install-qt linux desktop "$QT_VERSION" linux_gcc_64 --outputdir "$DEPS_DIR/Qt" ${QT_BASE:+--base "$QT_BASE"} && break
        [ "$attempt" -lt 3 ] || exit 1
        log "Qt download failed, retrying ($attempt/3)"; rm -rf "$DEPS_DIR/Qt/$QT_VERSION"; sleep 10
    done
fi
[ -x "$QT_PREFIX/bin/qtpaths" ] || { echo "Qt install failed: $QT_PREFIX/bin/qtpaths missing" >&2; exit 1; }

# ---------------------------------------------------------------------------------------------
VTK_PREFIX="$DEPS_DIR/vtk"
VTK_SERIES="${VTK_VERSION%.*}"
log "VTK $VTK_VERSION"
# Only the modules CMakeLists.txt asks for (their dependencies follow), plus OpenGL rendering.
# Keep in step with find_package(VTK ...) there and with install-deps-windows.ps1; a module
# added here changes this file's hash, so the workflow's cache builds VTK again.
modules=(CommonCore CommonColor CommonDataModel FiltersCore FiltersFlowPaths FiltersGeneral FiltersSources FiltersVerdict
         InteractionStyle InteractionWidgets IOGeometry IOParallel RenderingAnnotation RenderingContextOpenGL2
         RenderingCore RenderingFreeType RenderingGL2PSOpenGL2 RenderingOpenGL2 GUISupportQtQuick)
# Checked on every run, as a cached VTK would otherwise only fail later, in the app's configure
repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
for component in $(sed -n '/find_package(VTK/,/)/p' "$repo_root/CMakeLists.txt" | sed '1d;$d'); do
    [[ " ${modules[*]} " == *" $component "* ]] ||
        { echo "VTK module $component (CMakeLists.txt) is missing from modules in $0" >&2; exit 1; }
done
if [ ! -d "$VTK_PREFIX/lib/cmake/vtk-$VTK_SERIES" ]; then
    src="$DEPS_DIR/src"
    mkdir -p "$src"
    curl -fsSL "https://vtk.org/files/release/$VTK_SERIES/VTK-$VTK_VERSION.tar.gz" | tar -xz -C "$src"
    module_args=()
    for module in "${modules[@]}"; do module_args+=("-DVTK_MODULE_ENABLE_VTK_$module=YES"); done
    cmake -S "$src/VTK-$VTK_VERSION" -B "$src/vtk-build" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$VTK_PREFIX" \
        -DCMAKE_PREFIX_PATH="$QT_PREFIX" \
        -DBUILD_SHARED_LIBS=ON \
        -DBUILD_TESTING=OFF \
        -DVTK_BUILD_TESTING=OFF \
        -DVTK_BUILD_EXAMPLES=OFF \
        -DVTK_BUILD_DOCUMENTATION=OFF \
        -DVTK_WRAP_PYTHON=OFF \
        -DVTK_QT_VERSION=6 \
        -DVTK_GROUP_ENABLE_StandAlone=DONT_WANT \
        -DVTK_GROUP_ENABLE_Rendering=DONT_WANT \
        -DVTK_GROUP_ENABLE_Imaging=DONT_WANT \
        -DVTK_GROUP_ENABLE_Views=DONT_WANT \
        -DVTK_GROUP_ENABLE_Web=DONT_WANT \
        -DVTK_GROUP_ENABLE_MPI=DONT_WANT \
        "${module_args[@]}"
    cmake --build "$src/vtk-build" --parallel "$(nproc)"
    cmake --install "$src/vtk-build" >/dev/null
    rm -rf "$src"
fi

# ---------------------------------------------------------------------------------------------
OCCT_PREFIX="$DEPS_DIR/occt"
log "OpenCASCADE $OCCT_VERSION"
# Only what STEP import and fluidx use: no Draw, no OpenGL or X11, and none of visualization's
# optional libraries (freetype, FreeImage, TBB, ...), which TKService then does without; so the
# package bundles OpenCASCADE's own libraries alone. TKXCAF needs TKService and TKV3d, which
# is why visualization stays.
# Stamped with its version, so a cache restored from an older one builds it again
if [ "$(cat "$OCCT_PREFIX/.occt-version" 2>/dev/null)" != "$OCCT_VERSION" ]; then
    rm -rf "$OCCT_PREFIX"
    src="$DEPS_DIR/src"
    mkdir -p "$src"
    curl -fsSL "https://github.com/Open-Cascade-SAS/OCCT/archive/refs/tags/V${OCCT_VERSION//./_}.tar.gz" | tar -xz -C "$src"
    occt_src="$(find "$src" -mindepth 1 -maxdepth 1 -type d -name 'OCCT-*' | head -1)"
    cmake -S "$occt_src" -B "$src/occt-build" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DINSTALL_DIR="$OCCT_PREFIX" \
        -DBUILD_LIBRARY_TYPE=Shared \
        -DBUILD_MODULE_Draw=OFF \
        -DBUILD_MODULE_DETools=OFF \
        -DBUILD_DOC_Overview=OFF \
        -DBUILD_SAMPLES_QT=OFF \
        -DUSE_OPENGL=OFF -DUSE_GLES2=OFF -DUSE_XLIB=OFF \
        -DUSE_FREETYPE=OFF -DUSE_FREEIMAGE=OFF -DUSE_TBB=OFF -DUSE_VTK=OFF \
        -DUSE_FFMPEG=OFF -DUSE_RAPIDJSON=OFF -DUSE_DRACO=OFF -DUSE_TK=OFF -DUSE_OPENVR=OFF
    cmake --build "$src/occt-build" --parallel "$(nproc)"
    cmake --install "$src/occt-build" >/dev/null
    # Its license and the exception, which the package ships
    mkdir -p "$OCCT_PREFIX/share/licenses/opencascade"
    cp "$occt_src/LICENSE_LGPL_21.txt" "$occt_src/OCCT_LGPL_EXCEPTION.txt" "$OCCT_PREFIX/share/licenses/opencascade/"
    echo "$OCCT_VERSION" > "$OCCT_PREFIX/.occt-version"
    rm -rf "$src"
fi
[ -f "$OCCT_PREFIX/lib/cmake/opencascade/OpenCASCADEConfig.cmake" ] ||
    { echo "OpenCASCADE install failed: no $OCCT_PREFIX/lib/cmake/opencascade" >&2; exit 1; }

# ---------------------------------------------------------------------------------------------
log "Open MPI $OPENMPI_VERSION"
OPENMPI_VERSION="$OPENMPI_VERSION" "$(dirname "${BASH_SOURCE[0]}")/../build-openmpi.sh" "$DEPS_DIR/openmpi"

# ---------------------------------------------------------------------------------------------
VTK_DIR="$VTK_PREFIX/lib/cmake/vtk-$VTK_SERIES"
log "Environment for package-linux.sh"
{
    echo "QTPATHS=$QT_PREFIX/bin/qtpaths"
    echo "VTK_DIR=$VTK_DIR"
    echo "CMAKE_PREFIX_PATH=$QT_PREFIX:$OCCT_PREFIX"
    echo "OCCT_LICENSE_DIR=$OCCT_PREFIX/share/licenses/opencascade"
    echo "OPENFOAM_DIR=/usr/lib/openfoam/openfoam$OPENFOAM_VERSION"
    echo "OPENMPI_DIR=$DEPS_DIR/openmpi"
} | tee -a "${GITHUB_ENV:-/dev/null}"
