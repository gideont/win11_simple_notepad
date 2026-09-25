CXX = x86_64-w64-mingw32-g++
WINDRES = x86_64-w64-mingw32-windres
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -municode -mwindows -static -static-libgcc -static-libstdc++
LDLIBS = -lcomctl32 -lcomdlg32 -lshell32 -lole32 -luuid -lgdi32 -lgdiplus

TARGET = Nexusflow\ Notepad.exe
SRC = nexusflow_notepad.cpp
RES = nexusflow_notepad.res
ICON = nexusflow.ico
VERSION_FILE = version.txt
VERSION_HEADER = generated/version_info.h
VERSION_GENERATOR = tools/generate_version_header.awk
HIGHLIGHT_TEST = tests/highlighting_test.exe

.PHONY: all clean test-build

all: $(TARGET)

$(TARGET): $(SRC) $(RES) $(VERSION_HEADER)
	$(CXX) $(CXXFLAGS) $(SRC) $(RES) -o "$@" $(LDLIBS)

$(RES): nexusflow_notepad.rc $(ICON) $(VERSION_HEADER)
	$(WINDRES) $< -O coff -o $@

$(VERSION_HEADER): $(VERSION_FILE) $(VERSION_GENERATOR)
	mkdir -p $(dir $@)
	awk -v output="$@" -f $(VERSION_GENERATOR) $(VERSION_FILE)

test-build: $(HIGHLIGHT_TEST)

$(HIGHLIGHT_TEST): tests/highlighting.cpp $(SRC) $(VERSION_HEADER)
	$(CXX) $(filter-out -mwindows,$(CXXFLAGS)) -mconsole $< -o "$@" $(LDLIBS)

clean:
	rm -f $(TARGET) $(RES) $(VERSION_HEADER) $(HIGHLIGHT_TEST)
	rmdir generated 2>/dev/null || true
