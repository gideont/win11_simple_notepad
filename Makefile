CXX = x86_64-w64-mingw32-g++
WINDRES = x86_64-w64-mingw32-windres
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -municode -mwindows -static -static-libgcc -static-libstdc++
LDLIBS = -lcomctl32 -lcomdlg32 -lshell32 -lshlwapi -lole32 -luuid -lgdi32 -lgdiplus

TARGET = Nexusflow\ Notepad.exe
SRC = nexusflow_notepad.cpp
RES = nexusflow_notepad.res
ICON = nexusflow.ico

all: $(TARGET)

$(TARGET): $(SRC) $(RES)
	$(CXX) $(CXXFLAGS) $(SRC) $(RES) -o "$@" $(LDLIBS)

$(RES): nexusflow_notepad.rc $(ICON)
	$(WINDRES) $< -O coff -o $@

clean:
	rm -f $(TARGET) $(RES)
