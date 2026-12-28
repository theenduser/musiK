#!/bin/bash
set -e

source `dirname $0`/_env.sh

SRC_DIR=$(cd `dirname $0` && cd .. && pwd)
VERSION=$("$SRC_DIR/scripts/extract_version.sh")
OUTPUT_DIR=${MUSIK_OUTPUT_DIR:-$HOME/Desktop}
TMP_DIR=$(mktemp -d -t musik-build-win64-qt6-$(date +%Y-%m-%d-%H-%M-%S)-XXXXX)
cd $TMP_DIR

cp -R $SRC_DIR/win/installer .
mkdir installer/packages/musik/data

ARTIFACT_PATH=installer/packages/musik/data/
SUFFIX="${PACKAGE_VERSION:+-$PACKAGE_VERSION}"
ARTIFACT_NAME=musik-$VERSION$SUFFIX-win-x86_64-qt6-installer.exe

echo -e "version:\t$VERSION"
echo -e "source dir:\t$SRC_DIR"
echo -e "build dir:\t$TMP_DIR"

EXTRA_CMAKE_ARGS=""
if [ -n "${PACKAGE_VERSION:-}" ]; then
    EXTRA_CMAKE_ARGS="-DPACKAGE_VERSION=$PACKAGE_VERSION"
fi

cmake -DCMAKE_BUILD_TYPE=Release -GNinja $EXTRA_CMAKE_ARGS $SRC_DIR && ninja
# set -e misses a cmake-configure failure hidden inside `cmake && ninja`.
test -f ./musik.exe || { echo "ERROR: build failed, musik.exe was not produced" >&2; exit 1; }
# --no-compiler-runtime: suppress windeployqt's vc_redist.<arch>.exe installer;
# copy_vc_runtime below deploys the CRT DLLs app-local instead.
windeployqt6.exe ./musik.exe --dir $ARTIFACT_PATH --no-compiler-runtime --release
cp ./musik.exe $ARTIFACT_PATH
# Ship the PDB so the crash handler can symbolize crash.log via dbghelp at runtime.
cp ./musik.pdb $ARTIFACT_PATH
cp -R $QTDIR/plugins/multimedia $ARTIFACT_PATH
copy_vc_runtime "$ARTIFACT_PATH" x64

cd installer
cp $SRC_DIR/license.txt packages/musik/meta/

sed -Ei "s/<Version>(.*)<\/Version>/<Version>$VERSION<\/Version>/g" ./config/config.xml
sed -Ei "s/<Version>(.*)<\/Version>/<Version>$VERSION<\/Version>/g" ./packages/musik/meta/package.xml
sed -Ei "s/<ReleaseDate>(.*)<\/ReleaseDate>/<ReleaseDate>$(date +%Y-%m-%d)<\/ReleaseDate>/g" ./packages/musik/meta/package.xml

cat ./config/config.xml
cat ./packages/musik/meta/package.xml

binarycreator.exe --offline-only -c config/config.xml -p packages $ARTIFACT_NAME
cp "./$ARTIFACT_NAME" "$OUTPUT_DIR/"


