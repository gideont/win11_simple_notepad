<p align="center">
  <img src="assets/nexusflow-notepad-logo.png" width="128" alt="Nexusflow Notepad logo">
</p>

# Nexusflow Notepad

Nexusflow Notepad is a lightweight native Windows text editor built with C++17,
the Win32 API, and Microsoft RichEdit 4.1. It is designed for quick editing of
plain text, notes, configuration files, and source code without requiring a
separate language runtime.

## Features

- Multiple documents with closeable, reorderable tabs
- In-place naming for unsaved tabs
- Drag-and-drop opening of local files
- Logical line numbers that remain correct when text wraps
- Word wrapping enabled by default with a top-bar toggle
- Optional indentation preservation after Enter
- Automatic continuation of `-`, `*`, `+`, and numbered lists
- Find, replace, replace all, and Go to Line
- Undo, redo, cut, copy, paste, and select all
- UTF-8, UTF-8 BOM, and Windows-1252 file handling
- Recent-files menu and automatic workspace recovery
- Lightweight syntax highlighting for Python, JSON, JavaScript, TypeScript,
  SQL, Markdown, YAML, HTML, and CSS
- Status information for line, column, encoding, and detected file type

## Word wrap and line numbers

The `Word wrap` checkbox is checked when the application starts.

- When checked, long logical lines wrap to the editor width. The gutter shows a
  number on the first visual row and leaves wrapped continuation rows blank.
- When unchecked, logical lines do not wrap, a horizontal scrollbar is shown,
  and line numbers appear consecutively without wrapped-row gaps.
- Resizing the window or changing the checkbox reflows the editor and gutter.

`Keep indent on Enter` is independent of word wrapping and is unchecked by
default. Supported list markers continue automatically even when indentation
preservation is disabled.

## Run

After building, keep `version.txt` beside `Nexusflow Notepad.exe` so the About
dialog can read the displayed version, then launch the executable on Windows.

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
| `F1` | Keyboard shortcut reference |

## Application data

Nexusflow Notepad stores recent-file information and workspace recovery data in:

```text
%LOCALAPPDATA%\Nexusflow Notepad\
```

The recovered workspace includes tab order, document contents, modified state,
selection, scroll position, and window placement.

## Project layout

| Path | Purpose |
| --- | --- |
| `nexusflow_notepad.cpp` | Win32 application and editor implementation |
| `nexusflow_notepad.rc` | Icon and Windows version-resource metadata |
| `nexusflow.ico` | Embedded application icon |
| `version.txt` | Runtime display version read beside the executable |
| `Makefile` | MinGW-w64 cross-build |
| `docs/requirements.md` | Canonical product requirements |
| `assets/` | Logo source and exported artwork |

## Requirements and verification

The complete product specification is in
[docs/requirements.md](docs/requirements.md).

The source is warning-clean under the repository's MinGW-w64 build and produces
a PE32+ x86-64 Windows GUI executable. Native Windows interaction should still
be smoke-tested before publishing each release, especially wrapping, gutter
layout, file dialogs, drag-and-drop, and workspace recovery.
