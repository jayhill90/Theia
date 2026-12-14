#!/bin/bash
# Optional, Intel Macs only: fetch the Syphon SDK so local builds include Syphon output.
set -e
cd "$(dirname "$0")"
mkdir -p dep
cd dep
curl -L -o syphon.zip https://github.com/Syphon/Syphon-Framework/releases/download/5/Syphon.SDK.5.zip
unzip -q -o syphon.zip
rm -rf Syphon.framework
mv "Syphon SDK 5/Syphon.framework" .
rm -rf "Syphon SDK 5" __MACOSX syphon.zip .syphon-id
echo "Syphon.framework is in dep/. Rebuild the plugin."
