<p align="center">
  <img src="assets/nexusflow-notepad-logo.png" width="128" alt="Nexusflow Notepad logo">
</p>

# Nexusflow Notepad

Nexusflow Notepad is a lightweight native Windows text editor built with C++17,
the Win32 API, and Microsoft RichEdit 4.1. It is designed for quick editing of
plain text, notes, configuration files, and source code without requiring a
separate language runtime.

## Features

- Multiple documents with closeable, reorderable tabs and chevron controls for scrolling overflowed tabs
- In-place naming for unsaved tabs
- Drag-and-drop opening of local files
- Logical line numbers that remain correct when text wraps
- Word wrapping enabled by default, toggled from the Options menu
- Optional indentation preservation after Enter, toggled from the Options menu
- Block indentation and outdent with Tab, Shift+Tab, Space, and Shift+Space, with configurable spaces per Tab
- Automatic continuation of `-`, `*`, `+`, and numbered lists
- Find, replace, replace all, and Go to Line
- Undo, redo, cut, copy, paste, delete, and select all, including an editor right-click menu
- Brief status-bar confirmation after successful copy, cut, or paste
- UTF-8, UTF-8 BOM, and Windows-1252 file handling
- Recent-files menu and automatic workspace recovery
- Uniform white editor text for every file type, with plain-text paste and drop
- Status information for line, column, encoding, and detected file type
- A dark editor with light tab, menu, and status areas

## Tabs and workspace

Click `+` to open a new document. Tabs can be closed or reordered by dragging.
Modified tabs and the window title show an unsaved-change marker. Double-click
an unsaved tab to rename it; saved tabs use their actual filenames.
When the tabs exceed the available width, the left and right chevrons scroll the
tab strip. The buttons are disabled when there are no more tabs in that
direction, and each button and the `+` control has a tooltip. The active tab
remains selected and visible after workspace restoration and window resizing.

Closing a modified tab asks whether to save, discard, or cancel. Closing the
application preserves the open workspace, including unsaved edits, without
asking about each tab. The next launch restores the tab order, active tab,
contents, selection, scroll position, and window placement.

## Files and recent documents

The Open dialog accepts multiple files, and local files can also be dropped
onto the window. Opening an already-open file selects its existing tab. An
empty, unmodified `untitled` tab is replaced by the first file opened into it.
Save and Save As use Windows file dialogs when a destination is needed. New
files use UTF-8; existing UTF-8 BOM and Windows-1252 files keep their encoding
when saved. Files that are not valid UTF-8 are opened as Windows-1252.

The Open Recent menu lists up to ten existing files and provides a command to
clear the list. Successful opens and saves update that list.

## Editing and clipboard feedback

Right-click in the editor for Undo, Redo, Cut, Copy, Paste, Delete, and Select
All. Unavailable commands are disabled. Right-clicking selected text keeps the
selection. Successful copy, cut, and paste operations from keyboard shortcuts
or the context menu show a message in the status bar for about three seconds;
then the normal status text returns.

Find and Replace use the same bar. Selected text prefills the search field;
search is case-insensitive and wraps around the document. Enter finds the next
match, Shift+Enter finds the previous match, and Escape closes the bar. Go to
Line accepts a logical line number in the active document.

## Word wrap and line numbers

`Options > Word wrap` is checked when the application starts.

- When checked, long logical lines wrap to the editor width. The gutter shows a
  number on the first visual row and leaves wrapped continuation rows blank.
- When unchecked, logical lines do not wrap, a horizontal scrollbar is shown,
  and line numbers appear consecutively without wrapped-row gaps.
- Resizing the window or toggling the menu option reflows the editor and gutter.

`Options > Keep indent on Enter` is independent of word wrapping and is unchecked by
default. Supported list markers continue automatically even when indentation
preservation is disabled.

Select a block of text and press `Tab` to add leading spaces to each selected
logical line, or `Shift+Tab` to remove up to that many leading spaces. Press
`Space` to add exactly one leading space per line, or `Shift+Space` to remove
one leading space wherever present. The selection stays active so you can
repeat the shortcuts. A selection ending
at the start of the next line leaves that line alone. Each operation can be
undone in one step.

`Options > Spaces per Tab` sets the block indentation width from 1 to 16
spaces, with 4 by default. The selected width is remembered across launches.

## Run

After building, copy or launch `Nexusflow Notepad.exe` on Windows. The version is
embedded in the executable, so `version.txt` does not need to accompany it.

Development builds are unsigned. Windows may show an unknown-publisher or
SmartScreen warning. Public release artifacts should be code-signed with a
trusted Authenticode certificate.

## Build from source

The provided Makefile cross-compiles a 64-bit Windows GUI executable with
MinGW-w64. On Debian, Ubuntu, or WSL:

```bash
sudo apt update
sudo apt install make mingw-w64
make -j2
```

The output is:

```text
Nexusflow Notepad.exe
```

To remove generated build artifacts:

```bash
make clean
```

The Makefile statically links the GCC and C++ runtimes. Windows system libraries,
including `Msftedit.dll`, are still used by the application.

The build reads `version.txt` and embeds that value in both the About dialog and
the Windows executable metadata. Change `version.txt` and rebuild to create an
executable with a new version.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+N` | New document |
| `Ctrl+O` | Open one or more files |
| `Ctrl+S` | Save |
| `Ctrl+Shift+S` | Save As |
| `Ctrl+W` | Close the active tab |
| `Ctrl+F` | Find |
| `Ctrl+H` | Replace |
| `Ctrl+G` | Go to Line |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Ctrl+X` / `Ctrl+C` / `Ctrl+V` | Cut / copy / paste |
| `Ctrl+A` | Select all |
| `Delete` | Delete selected text |
| `Tab` | Indent selected lines by the configured number of spaces |
| `Shift+Tab` | Remove up to the configured number of leading spaces from selected lines |
| `Space` | Add one leading space to each selected line |
| `Shift+Space` | Remove one leading space from each selected line where present |
| `Shift+Enter` | Insert a line without continuing a list marker |
| `Alt+F4` | Exit the application |
| `F1` | Keyboard shortcut reference |

## Application data

Nexusflow Notepad stores recent-file information, the indentation width, and workspace recovery data in:

```text
%LOCALAPPDATA%\Nexusflow Notepad\
```

The recovered workspace includes tab order, document contents, modified state,
selection, scroll position, and window placement. Unmodified saved files are
reloaded from disk when the workspace opens; unsaved changes are restored from
the saved workspace.

## Project layout

| Path | Purpose |
| --- | --- |
| `nexusflow_notepad.cpp` | Win32 application and editor implementation |
| `nexusflow_notepad.rc` | Icon and Windows version-resource metadata |
| `nexusflow.ico` | Embedded application icon |
| `version.txt` | Version embedded into the application during compilation |
| `Makefile` | MinGW-w64 cross-build |
| `tools/generate_version_header.awk` | Validates and converts `version.txt` into build constants |
| `tests/highlighting.cpp` | Native Windows editor, clipboard, and tab regression checks |
| `docs/requirements.md` | Canonical product requirements |
| `AGENTS.md` | Repository development standards for coding agents |
| `assets/` | Logo source and exported artwork |

## Requirements and verification

The complete product specification is in
[docs/requirements.md](docs/requirements.md).

The source is warning-clean under the repository's MinGW-w64 build and produces
a PE32+ x86-64 Windows GUI executable. Native Windows interaction should still
be smoke-tested before publishing each release, especially wrapping, gutter
layout, file dialogs, drag-and-drop, and workspace recovery.

Build the native regression test with `make test-build`, then run
`tests/highlighting_test.exe` on Windows (or `./tests/highlighting_test.exe` from
WSL with Windows interoperability enabled). It checks editor text color across
file types, typing, tab changes, wrapping, selection, rich-text paste, and
undo/redo, and configurable block indentation with wrapping enabled and disabled.
It also checks copy/cut/paste status feedback, right-click selection,
restored-tab visibility, and resizing. Selection checks include repeated
Shift+Up/Down across scrolling and upward Shift+click with wrapping on and off.
The test creates a private Windows window station, desktop, and clipboard, so
it does not alter your clipboard or load or save your workspace. Physical
mouse dragging, visual checks of the dark editor and light controls, and full
close/reopen workspace cycles still require manual Windows checks.
