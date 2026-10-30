#!/usr/bin/env bash

# Download linuxdeploy if not present
if [[ ! -f ./linuxdeploy-x86_64.AppImage ]]; then
  echo "downloading linuxdeploy-x86_64.AppImage"
  wget https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
  chmod +x linuxdeploy-x86_64.AppImage
fi


# Download the Qt plugin if not present
if [[ ! -f ./linuxdeploy-plugin-qt-x86_64.AppImage ]]; then
  echo "downloading linuxdeploy-plugin-qt-x86_64.AppImage"
  wget https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage
  chmod +x linuxdeploy-plugin-qt-x86_64.AppImage
fi


# building the binary
mkdir -p build
echo "build the binary"
cd build
echo "Configuring..."
cmake .. -DCMAKE_INSTALL_PREFIX=/usr -DVTK_DIR=$HOME/.local/lib/cmake/vtk-9.4
echo "building..."
make -j$(nproc)
echo "Installing to AppDir..."
make install DESTDIR=../AppDir

cd ..

# building appimage
echo "build appimage"
export QMAKE=qmake6
export QML_SOURCES_PATHS=./qml/
export LD_LIBRARY_PATH=/usr/local/lib:$HOME/.local/lib:$LD_LIBRARY_PATH
export NO_STRIP=1
export EXTRA_QT_PLUGINS=
./linuxdeploy-x86_64.AppImage \
--appdir AppDir \
-d ../linux_build/Ryujin.desktop \
-i ../linux_build/Ryujin.png \
--plugin qt \
--output appimage
