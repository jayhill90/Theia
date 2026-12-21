# Theia - video synthesis for VCV Rack
# If RACK_DIR is not defined when calling the Makefile, default to two directories above
RACK_DIR ?= ../..

include $(RACK_DIR)/arch.mk

FLAGS +=
CFLAGS +=
CXXFLAGS +=
LDFLAGS +=

SOURCES += $(wildcard src/*.cpp)

# The renderer calls OpenGL directly. On Windows a DLL has to name the import library;
# on Mac and Linux those symbols resolve from the Rack process at load time.
ifdef ARCH_WIN
	LDFLAGS += -lopengl32
	# Spout output: the SpoutGL sources are in third_party/spout and are built into the plugin.
	SOURCES += $(wildcard third_party/spout/*.cpp)
	FLAGS += -DTHEIA_SPOUT -Ithird_party/spout
	LDFLAGS += -ld3d11 -ldxgi -lgdi32 -lcomctl32 -lversion -lwinmm -luser32 -lshell32 -ladvapi32 -lshlwapi -lpsapi -lole32
	DISTRIBUTABLES += third_party/spout/LICENSE
endif
# Third-party code: its warnings (mostly MSVC-only pragmas) are not ours to fix and bury our own.
build/third_party/%.cpp.o: CXXFLAGS += -w
# Our own bridge file includes Spout's headers; quiet only the two warnings they raise there.
build/src/SpoutBridge.cpp.o: CXXFLAGS += -Wno-unknown-pragmas -Wno-unused-variable

# Syphon output (macOS): Syphon's source is in third_party/syphon and is built into the plugin,
# for Intel and Apple Silicon alike. THEIA_NO_SYPHON=1 leaves it out.
ifdef ARCH_MAC
ifndef THEIA_NO_SYPHON
	SOURCES += $(wildcard third_party/syphon/*.m) $(wildcard third_party/syphon/*.c) src/SyphonBridge.mm
	FLAGS += -DTHEIA_SYPHON
	LDFLAGS += -framework Cocoa -framework OpenGL -framework IOSurface
	DISTRIBUTABLES += third_party/syphon/License.txt
endif
endif
# Syphon's files need its prefix header, are not written for ARC, and get a class-name prefix so they
# cannot clash with another copy of Syphon in the same process.
SYPHON_FLAGS := -w -fno-objc-arc -include third_party/syphon/TheiaSyphonPrefix.h -Ithird_party/syphon -DSYPHON_CORE_SHARE -DSYPHON_UNIQUE_CLASS_NAME_PREFIX=Theia
build/third_party/syphon/%.o: CFLAGS += $(SYPHON_FLAGS)
build/src/SyphonBridge.mm.o: CXXFLAGS += -fno-objc-arc -Ithird_party/syphon -DSYPHON_UNIQUE_CLASS_NAME_PREFIX=Theia

DISTRIBUTABLES += $(wildcard LICENSE*)
DISTRIBUTABLES += $(wildcard presets)

include $(RACK_DIR)/plugin.mk
