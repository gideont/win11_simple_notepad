# Nexusflow Notepad Requirements

## Product and platform

- **REQ-001:** The product shall be named **Nexusflow Notepad**.
- **REQ-002:** The product shall be a lightweight Windows desktop application for fast, distraction-free editing of plain text, source code, configuration files, structured text, and notes.
- **REQ-003:** The application shall run as a standalone Windows application without requiring the user to install a separate programming-language runtime.
- **REQ-004:** The application shall display its product icon in the application window and in Windows.
- **REQ-005:** The application shall expose its current version in the About dialog, opened from the Help menu.
- **REQ-006:** The build shall read the version from `version.txt` and embed the same value in the About dialog and Windows executable metadata so that the version remains available when the executable is copied without supporting files.

## Main window and appearance

- **REQ-010:** The main window shall contain a menu bar, a tab strip, a text-editing area, an optional find-and-replace bar, and a status bar.
- **REQ-011:** The application shall use a dark, distraction-free editor theme with uniform white document text and clear selection, focus, hover, and current-line backgrounds.
- **REQ-012:** The tab strip shall use compact rounded tabs and shall clearly distinguish the selected tab from inactive tabs.
- **REQ-013:** The menu bar and status bar shall use a contrasting light-grey appearance.
- **REQ-014:** The default window size shall be approximately 1000 by 700 pixels, and the window shall not be resizable below 700 by 450 pixels.
- **REQ-015:** The application shall remember and restore the window's previous size and position.
- **REQ-016:** The window title shall show the active document's name, its unsaved-change indicator when applicable, and the product name.

## Text editing

- **REQ-020:** The application shall allow users to enter and edit plain text.
- **REQ-021:** The editor shall support standard text operations, including selection, cut, copy, paste, undo, redo, and select all, with familiar Windows keyboard behavior.
- **REQ-022:** The editor shall use a monospaced font suitable for text and source-code editing.
- **REQ-023:** The Options menu shall provide a checkable `Word wrap` item that is checked by default. Changing it shall reflow the editor immediately: when checked, long logical lines wrap to the editor width; when unchecked, each logical line remains on one visual row and horizontal scrolling is available.
- **REQ-024:** A tab character shall align to four character spaces.
- **REQ-024A:** With text selected, Tab shall add leading spaces to each selected logical line and Shift+Tab shall remove up to the same number of leading spaces. The selection shall remain active for repeated indentation, and a selection ending at the beginning of the next line shall leave that line unchanged. Each block indentation shall be a single undoable operation.
- **REQ-024B:** `Options > Spaces per Tab` shall allow selection of a block indentation width from 1 to 16 spaces, defaulting to 4 and remembered across launches.
- **REQ-024C:** With text selected, Space shall add one leading space per selected logical line and Shift+Space shall remove one leading space where present, independently of the configured Tab width. The selection, line boundaries, and undo behavior shall follow REQ-024A.
- **REQ-025:** The editor shall show newline-delimited logical line numbers in a dedicated gutter. With word wrapping enabled, only the first visual row of each logical line shall be numbered and wrapped continuation rows shall remain blank; with wrapping disabled, the gutter shall show consecutive numbers without wrapped-row gaps.
- **REQ-026:** The line-number gutter shall reserve space for at least three digits and shall expand for longer documents.
- **REQ-027:** The editor shall visually highlight the line containing the cursor.
- **REQ-028:** The status bar shall continuously show the cursor's one-based line and column.
- **REQ-029:** Resizing the editor or toggling word wrapping shall immediately reposition subsequent line numbers to match the current visual layout.

## Documents and tabs

- **REQ-030:** The application shall support multiple open documents in tabs.
- **REQ-031:** Each tab shall display the document's filename, or `untitled` for a new unnamed document.
- **REQ-032:** A tab with unsaved changes shall display a visible unsaved-change marker.
- **REQ-033:** Each tab shall provide a close control.
- **REQ-034:** Users shall be able to reorder tabs by dragging them left or right.
- **REQ-035:** The tab strip shall remain usable when there are more tabs than can fit in the available width.
- **REQ-036:** Clicking the `+` button in the tab strip shall create a new document.
- **REQ-037:** Double-clicking an unsaved tab shall allow its name to be edited in place.
- **REQ-038:** Pressing Enter or clicking away shall accept a non-empty tab name; pressing Escape shall cancel the rename.
- **REQ-039:** A renamed unsaved tab shall remain unsaved and shall not create or rename a file on disk.
- **REQ-040:** The application shall remove any directory components from a name entered for an unsaved tab and retain only the final name.
- **REQ-041:** Saved tabs shall always use their real filename and shall not be renameable from the tab strip.
- **REQ-042:** Attempting to rename a saved tab shall show a brief explanation that saved tabs use their real filename.
- **REQ-043:** The name assigned to an unsaved tab shall be proposed as its filename during its first Save As operation.
- **REQ-044:** If the final tab is closed while the application remains open, the application shall immediately create a new empty document.

## Creating, opening, saving, and closing files

- **REQ-050:** Users shall be able to create a new document through the File menu and with `Ctrl+N`.
- **REQ-051:** Users shall be able to select and open one or multiple files through the File menu and with `Ctrl+O`.
- **REQ-052:** Users shall be able to open local files by dragging and dropping them onto the application window.
- **REQ-053:** Dropped directories and other non-file items shall not be opened as documents.
- **REQ-054:** Opening a file that is already open shall select its existing tab instead of opening a duplicate tab.
- **REQ-055:** When a file is opened while the active tab is unnamed, empty, and unmodified, the opened file shall replace that empty tab.
- **REQ-056:** Users shall be able to save the active document through the File menu and with `Ctrl+S`.
- **REQ-057:** Saving an unnamed document shall prompt the user to choose its destination and filename.
- **REQ-058:** Users shall be able to save the active document to a different destination through Save As and with `Ctrl+Shift+S`.
- **REQ-059:** Cancelling a Save or Save As destination prompt shall leave the document open and unchanged.
- **REQ-060:** After a successful save, the tab shall use the saved filename, the unsaved-change marker shall be cleared, the file type shall be refreshed, and the application shall briefly confirm where the file was saved.
- **REQ-061:** If a file cannot be opened or saved, the application shall show an error containing the affected path and a useful reason, without closing or discarding the document.
- **REQ-062:** Users shall be able to close the active tab through the File menu and with `Ctrl+W`.
- **REQ-063:** Closing an unmodified tab shall not require confirmation.
- **REQ-064:** Closing a modified tab shall ask the user whether to save, discard, or cancel.
- **REQ-065:** Choosing Save while closing a modified tab shall close it only after a successful save.
- **REQ-066:** Choosing Discard shall close the modified tab without saving it.
- **REQ-067:** Choosing Cancel, cancelling the save destination, or encountering a save failure shall keep the modified tab open.
- **REQ-068:** Users shall be able to exit the application through the File menu and the standard quit shortcut.

## Character encodings

- **REQ-070:** New documents shall use UTF-8 by default.
- **REQ-071:** The application shall open UTF-8 files with or without a byte-order mark.
- **REQ-072:** If a file is not valid UTF-8, the application shall attempt to open it as Windows-1252 text.
- **REQ-073:** Saving an existing document shall preserve whether it uses UTF-8, UTF-8 with a byte-order mark, or Windows-1252.
- **REQ-074:** The status bar shall show the active document's current encoding as `UTF-8`, `UTF-8 BOM`, or `Windows-1252`.

## Recent files

- **REQ-080:** The File menu shall provide an Open Recent submenu.
- **REQ-081:** Successfully opened or saved files shall be placed at the top of the recent-files list.
- **REQ-082:** The recent-files list shall contain no duplicate paths and shall retain at most ten files.
- **REQ-083:** Recent files that no longer exist shall not be displayed.
- **REQ-084:** Selecting a recent file shall open it using the normal file-opening behavior.
- **REQ-085:** Users shall be able to clear the recent-files list.
- **REQ-086:** When there are no recent files, the submenu shall show a disabled `No recent files` item.
- **REQ-087:** The recent-files list shall remain available after the application is restarted.

## Find, replace, and navigation

- **REQ-090:** Users shall be able to open a compact Find bar through the Edit menu and with `Ctrl+F`.
- **REQ-091:** Users shall be able to open the same bar with replacement controls through the Edit menu and with `Ctrl+H`.
- **REQ-092:** If text is selected when Find or Replace is opened, that text shall prefill the search field.
- **REQ-093:** Users shall be able to find the next or previous occurrence of non-empty search text.
- **REQ-094:** Search shall be case-insensitive and shall wrap between the beginning and end of the document.
- **REQ-095:** Pressing Enter in the search field shall find the next occurrence.
- **REQ-096:** Replace shall replace a matching current selection and then find the next occurrence.
- **REQ-097:** Replace All shall process the entire active document and provide the number of replacements made.
- **REQ-098:** Users shall be able to close the Find bar with its close control or the Escape key, after which focus shall return to the editor.
- **REQ-099:** Users shall be able to invoke Go to Line through the Edit menu and with `Ctrl+G`.
- **REQ-100:** Go to Line shall accept only line numbers that exist in the active document, move the cursor to the beginning of the chosen line, center it in view, and return focus to the editor.

## List continuation

- **REQ-110:** When the cursor is on a line beginning with optional indentation followed by `-`, `*`, or `+` and a space, pressing Enter shall start the next line with the same indentation and list marker.
- **REQ-111:** Pressing `Shift+Enter` on such a list line shall create a new line without continuing the list marker.
- **REQ-112:** Automatic list continuation shall not occur when text is selected or when the text before the cursor does not match a supported list prefix.
- **REQ-113:** When the cursor is on a line beginning with optional indentation followed by a decimal number, a period, and a space, pressing Enter shall continue the list with the incremented number.
- **REQ-114:** The Options menu shall provide a checkable `Keep indent on Enter` item that is unchecked by default. When checked, Enter on a non-list line shall preserve its leading spaces or tabs; list continuation shall continue to take precedence.

## File types and text appearance

- **REQ-120:** The application shall identify a document's file type from its filename extension.
- **REQ-121:** The status bar shall display the active document's identified file type.
- **REQ-122:** Unrecognized extensions and documents without a recognized extension shall be identified as `Plain Text`.
- **REQ-123:** The application shall render all document text in the same white foreground for every file type, including Python, JSON, JavaScript, TypeScript, SQL, Markdown, YAML, HTML, CSS, and plain text.
- **REQ-124:** Keywords, strings, numbers, comments, properties, tags, headings, and emphasis shall use the same white text as ordinary words; syntax coloring shall not be applied.
- **REQ-125:** Renaming an unsaved tab or saving under a different extension shall immediately update the displayed file type while keeping all document text white.
- **REQ-126:** Editor formatting shall affect presentation only and shall preserve document text, selection (including its anchor and active end), scroll position, modified state, and undo/redo history. Deferred formatting shall not interrupt extending a selection with the mouse or Shift+arrow keys.
- **REQ-127:** Loaded, restored, typed, pasted, and dropped text shall remain white across tab changes, line breaks, and wrapping. Paste and text drop shall accept plain text without importing source colors or rich formatting.

## Workspace recovery

- **REQ-130:** Closing the application normally shall preserve the complete workspace without prompting the user to save or discard each open modified document.
- **REQ-131:** The preserved workspace shall include tab order, the active tab, saved file paths, custom names of unsaved tabs, complete text of unsaved and modified documents, modification state, encoding, cursor position, vertical scroll position, and horizontal scroll position.
- **REQ-132:** The next application launch shall restore the preserved workspace and window geometry.
- **REQ-133:** If no valid workspace can be restored, the application shall open with one new empty `untitled` document.
- **REQ-134:** An unmodified saved document shall be reloaded from its file so that changes made outside the application while it was closed are visible.
- **REQ-135:** A modified document shall be restored from its preserved text so its unsaved changes are not lost.
- **REQ-136:** If a previously open file is missing or cannot be read, the application shall restore the preserved text and mark the document as modified.
- **REQ-137:** Invalid individual entries in a recovered workspace shall not prevent other valid tabs from being restored.
- **REQ-138:** If the workspace cannot be preserved during exit, the application shall explain the failure and allow the user either to cancel exiting or to close without recovery.

## Menus and help

- **REQ-140:** The menu bar shall contain File, Edit, Options, and Help menus. Options shall contain Word wrap, Keep indent on Enter, and Spaces per Tab; these controls shall not appear in the tab bar.
- **REQ-141:** The File menu shall provide New, Open, Save, Save As, Open Recent, Close Tab, and Exit actions.
- **REQ-142:** The Edit menu shall provide Find, Replace, and Go to Line actions.
- **REQ-143:** The Help menu shall provide Keyboard Shortcuts and About actions.
- **REQ-144:** Pressing `F1` shall open a keyboard-shortcut reference.
- **REQ-145:** The shortcut reference shall list the shortcuts for New, Open, Save, Save As, Close Tab, Find, Replace, Go to Line, and block indentation and outdent, and shall explain how to create and rename tabs with the mouse.
- **REQ-146:** The About dialog shall show the product name, current version, and a concise description of the application's purpose and principal capabilities.
