#!/bin/sh

COMMIT_HASH="2bac6f8c57bf471df0d2a1e8a8ec023c7801dddf"

echo "Sample assets commit: $COMMIT_HASH"

if [ -d gltf-samples ]; then
    echo "Removing old samples"
    rm -r gltf-samples
fi

echo "Downloading glTF sample assets..."
wget https://github.com/KhronosGroup/glTF-Sample-Assets/archive/$COMMIT_HASH.tar.gz

echo "Extracting..."
tar xaf $COMMIT_HASH.tar.gz
mv glTF-Sample-Assets-$COMMIT_HASH gltf-samples
rm $COMMIT_HASH.tar.gz

echo "Done!"
