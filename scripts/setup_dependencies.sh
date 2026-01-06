#!/usr/bin/env bash
set -e

INSTALL_PREFIX="$HOME/.local"
VTK_VERSION="9.4.0"
VTK_MAJOR_MINOR="9.4"
VTK_SOURCE_URL="https://www.vtk.org/files/release/${VTK_MAJOR_MINOR}/VTK-${VTK_VERSION}.tar.gz"
TEMP_DIR="/tmp/vtk_build_temp"

# Check if VTK is already installed
if [ -d "${INSTALL_PREFIX}/lib/cmake/vtk-${VTK_MAJOR_MINOR}" ]; then
    echo "VTK ${VTK_MAJOR_MINOR} appears to be already installed in ${INSTALL_PREFIX}."
    echo "Skipping installation."
    exit 0
fi

echo "VTK not found in ${INSTALL_PREFIX}. Starting build process..."

# Create temp directory
mkdir -p "$TEMP_DIR"
cd "$TEMP_DIR"

# Download VTK
if [ ! -f "VTK-${VTK_VERSION}.tar.gz" ]; then
    echo "Downloading VTK ${VTK_VERSION}..."
    wget "$VTK_SOURCE_URL"
fi

# Extract
if [ ! -d "VTK-${VTK_VERSION}" ]; then
    echo "Extracting VTK..."
    tar -xzf "VTK-${VTK_VERSION}.tar.gz"
fi

# Build
mkdir -p "VTK-${VTK_VERSION}/build"
cd "VTK-${VTK_VERSION}/build"

echo "Configuring VTK..."
cmake .. \
    -DCMAKE_INSTALL_PREFIX="$INSTALL_PREFIX" \
    -DCMAKE_BUILD_TYPE=Release \
    -DVTK_GROUP_ENABLE_Qt=YES \
    -DVTK_QT_VERSION=6 \
    -DVTK_MODULE_ENABLE_VTK_GUISupportQtQuick=YES \
    -DVTK_GROUP_ENABLE_Rendering=YES \
    -DVTK_GROUP_ENABLE_StandAlone=YES \
    -DVTK_WRAP_PYTHON=OFF \
    -DVTK_WRAP_JAVA=OFF \
    -DVTK_USE_MPI=OFF

echo "Building VTK (this may take a while)..."
if ! make -j$(nproc); then
    echo "Parallel build failed. Retrying with -j1 to show error..."
    make -j1
    exit 1
fi

echo "Installing VTK..."
make install

echo "Cleaning up..."
cd /
rm -rf "$TEMP_DIR"

echo "VTK installed successfully to ${INSTALL_PREFIX}"
