CROSS ?= x86_64-w64-mingw32-
CPPFLAGS = -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00
CXXFLAGS = -std=c++17 -Os -fstack-protector-strong -Wall -Wextra -Wpedantic -ffunction-sections -fdata-sections
LIBS = -lwindowscodecs -lole32 -lruntimeobject -luuid -lshell32 -lshcore -lgdi32 -lmsimg32 -luser32 -ladvapi32
JOBSRC = src/main.cpp src/crop.hpp src/output.hpp src/hotkey.hpp src/resources.h src/visual.hpp src/appearance.hpp src/shade.hpp src/dim_strip.hpp src/tray_menu.hpp src/surface.hpp src/release.hpp src/update_notice.hpp src/upgrade_tx.hpp
.PHONY: all setup package release test app source
all: test setup
app: build/SnipIT.exe
build:
	mkdir -p $@
build/res.o: src/app.rc src/resources.h src/app.manifest src/snipit.ico | build
	$(CROSS)windres -I src -i src/app.rc -o $@
build/SnipIT.exe: $(JOBSRC) build/res.o
	$(CROSS)g++ $(CPPFLAGS) $(CXXFLAGS) -static -municode -mwindows -s -Wl,--gc-sections,--no-insert-timestamp,--dynamicbase,--high-entropy-va,--nxcompat -o $@ src/main.cpp build/res.o $(LIBS)
test: | build
	$(CXX) -std=c++17 -Wall -Wextra -Wpedantic -Werror tests/crop.cpp -o build/crop-test
	./build/crop-test
	$(CXX) -std=c++17 -Wall -Wextra -Wpedantic -Werror tests/hotkey.cpp -o build/hotkey-test
	./build/hotkey-test
	$(CXX) -std=c++17 -Wall -Wextra -Wpedantic -Werror tests/visual.cpp -o build/visual-test
	./build/visual-test
	$(CXX) -std=c++17 -Wall -Wextra -Wpedantic -Werror tests/upgrade.cpp -o build/upgrade-test
	./build/upgrade-test
source: | build
	python3 source.py
setup: app build/SnipIT-Upgrade.exe
	$(MAKE) package

# Repackage existing binaries without recompiling or overwriting them.
# An approved signing pipeline can place signed inputs in build/ first.
package: source
	test -f build/SnipIT.exe && test -f build/SnipIT-Upgrade.exe
	makensis -V2 installer.nsi

release: all windows-test
	python3 tools/release_assets.py


# Cross-build a standalone smoke test, then run it on a Windows machine.
.PHONY: windows-test
windows-test: build/windows-output-test.exe
build/windows-output-test.exe: tests/windows-output.cpp src/output.hpp src/crop.hpp | build
	$(CROSS)g++ $(CPPFLAGS) $(CXXFLAGS) -static -o $@ tests/windows-output.cpp $(LIBS)

# Compare CPU paths on this machine with a locally extracted earlier release.
.PHONY: benchmark
benchmark:
	CXX="$(CXX)" python3 tests/performance.py "$(BASELINE)"

windows-test: build/windows-overlay-test.exe
build/windows-overlay-test.exe: tests/windows-overlay.cpp src/dim_strip.hpp src/shade.hpp src/crop.hpp src/surface.hpp | build
	$(CROSS)g++ $(CPPFLAGS) $(CXXFLAGS) -static -o $@ tests/windows-overlay.cpp $(LIBS)

build/upgrader-res.o: src/upgrader.rc | build
	$(CROSS)windres -I src -i src/upgrader.rc -o $@
build/SnipIT-Upgrade.exe: src/upgrader.cpp src/upgrade_tx.hpp src/release.hpp build/upgrader-res.o | build
	$(CROSS)g++ $(CPPFLAGS) $(CXXFLAGS) -static -municode -s -Wl,--gc-sections,--no-insert-timestamp,--dynamicbase,--high-entropy-va,--nxcompat -o $@ src/upgrader.cpp build/upgrader-res.o -lversion -ladvapi32
