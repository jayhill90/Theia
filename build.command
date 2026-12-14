#!/bin/bash
# Double-click in Finder to build Theia and install it into VCV Rack 2.
# Output is also saved to build.log next to this file.
cd "$(dirname "$0")"
export PATH="/usr/local/bin:/opt/homebrew/bin:$PATH"
{
	echo "== Theia build $(date) =="
	echo "arch: $(uname -m)   macOS: $(sw_vers -productVersion)   xcode: $(xcode-select -p 2>&1)"
	c++ --version 2>&1 | head -1
	for t in make c++ jq zstd; do printf '%s: ' "$t"; command -v "$t" || echo MISSING; done

	# Some Command Line Tools installs lose track of the C++ standard library
	# headers ("'cstddef' file not found"). Find them and point the compiler at them.
	SDK="$(xcrun --sdk macosx --show-sdk-path 2>/dev/null)"
	echo "sdk: ${SDK:-not found}"
	ls /Library/Developer/CommandLineTools/SDKs 2>/dev/null | tr '\n' ' '; echo
	if ! echo '#include <cstddef>' | c++ -std=c++11 -stdlib=libc++ -x c++ -fsyntax-only - 2>/dev/null; then
		echo "compiler cannot find C++ headers on its own; searching"
		[ -n "$SDK" ] && export SDKROOT="$SDK"
		for d in "$SDK/usr/include/c++/v1" \
		         /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1 \
		         /Library/Developer/CommandLineTools/SDKs/MacOSX*.sdk/usr/include/c++/v1 \
		         /Library/Developer/CommandLineTools/usr/include/c++/v1 \
		         /Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk/usr/include/c++/v1; do
			if [ -f "$d/cstddef" ]; then
				echo "using C++ headers in $d"
				export CXXFLAGS="-isystem $d"
				break
			fi
		done
		if ! echo '#include <cstddef>' | c++ -std=c++11 -stdlib=libc++ $CXXFLAGS -x c++ -fsyntax-only -; then
			echo "STILL BROKEN: the Command Line Tools need reinstalling:"
			echo "  sudo rm -rf /Library/Developer/CommandLineTools && xcode-select --install"
		fi
	fi

	make RACK_DIR="$HOME/Rack-SDK" install
	status=$?
	echo "BUILD EXIT: $status"
	if [ $status -eq 0 ]; then
		echo "Installed. Restart VCV Rack to load Theia."
	else
		echo "Build failed. Nothing was installed."
	fi
} 2>&1 | tee build.log
