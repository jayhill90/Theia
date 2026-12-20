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

# Syphon output: optional, for local Intel-Mac builds only. It is switched on when
# dep/Syphon.framework exists (run ./get-syphon.sh). Library and cross-compiled builds
# never have that folder, so they build without it and the SYPHON button reports that.
ifdef ARCH_MAC
ifdef ARCH_X64
ifndef CROSS_COMPILE
ifneq (,$(wildcard dep/Syphon.framework))
	SOURCES += src/SyphonBridge.mm
	FLAGS += -DTHEIA_SYPHON -Fdep
	LDFLAGS += -Fdep -framework Syphon -framework Cocoa -framework OpenGL -Wl,-rpath,@loader_path/dep
	DISTRIBUTABLES += dep/Syphon.framework/Versions/A
	THEIA_SYPHON := 1
endif
endif
endif
endif

DISTRIBUTABLES += $(wildcard LICENSE*)
DISTRIBUTABLES += $(wildcard presets)

include $(RACK_DIR)/plugin.mk

# The stock Syphon binary expects to live in an app bundle. Point its install
# name at an rpath so the plugin finds the copy shipped in its own dep/ folder.
ifdef THEIA_SYPHON
dep/.syphon-id:
	$(INSTALL_NAME_TOOL) -id @rpath/Syphon.framework/Versions/A/Syphon dep/Syphon.framework/Versions/A/Syphon
	touch $@

$(TARGET): | dep/.syphon-id
endif
