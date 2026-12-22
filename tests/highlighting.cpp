// Exercise white-only editor text against Windows Msftedit.dll.
#define wWinMain NexusflowApplicationMain
#include "../nexusflow_notepad.cpp"
#undef wWinMain

#include <cstdio>
#include <richole.h>

namespace {
constexpr COLORREF kWhite = RGB(220, 220, 220);
int failures = 0;

void Check(bool passed, const char* label) {
    std::printf("%s: %s\n", passed ? "PASS" : "FAIL", label);
    if (!passed) ++failures;
}

void Select(LONG begin, LONG end) {
    CHARRANGE range{begin, end};
    SendMessageW(gEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&range));
}

void Load(const wchar_t* name, const wstring& text) {
    gLoading = true;
    gDocuments[gActive].name = name;
    gDocuments[gActive].path.clear();
    SetEditText(text);
    Select(-1, -1);
    SendMessageW(gEdit, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(gEdit, EM_SETMODIFY, FALSE, 0);
    gLoading = false;
    ApplyEditorFormatting();
}

COLORREF SelectionColor() {
    CHARFORMAT2W format{};
    format.cbSize = sizeof(format);
    SendMessageW(gEdit, EM_GETCHARFORMAT, SCF_SELECTION,
                 reinterpret_cast<LPARAM>(&format));
    return (format.dwMask & CFM_COLOR) && !(format.dwEffects & CFE_AUTOCOLOR)
        ? format.crTextColor : CLR_INVALID;
}

void CheckWhite(const char* label) {
    const wstring text = GetPositionAlignedEditText();
    const LRESULT mask = SendMessageW(gEdit, EM_SETEVENTMASK, 0, 0);
    CHARRANGE selection{};
    SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    bool matches = true;
    for (LONG i = 0; i < static_cast<LONG>(text.size()); ++i) {
        if (text[i] == L'\r' || text[i] == L'\n') continue;
        Select(i, i + 1);
        if (SelectionColor() != kWhite) {
            std::printf("  first incorrect color at character %ld\n", i);
            matches = false;
            break;
        }
    }
    SendMessageW(gEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    SendMessageW(gEdit, EM_SETEVENTMASK, 0, mask);
    Check(matches, label);
}

CHARRANGE Selection() {
    CHARRANGE range{};
    SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&range));
    return range;
}

void ShiftKey(UINT key) {
    BYTE keys[256]{};
    keys[VK_SHIFT] = 0x80;
    SetKeyboardState(keys);
    SendMessageW(gEdit, WM_KEYDOWN, key, 1);
    SendMessageW(gEdit, WM_KEYUP, key, 1);
    ZeroMemory(keys, sizeof(keys));
    SetKeyboardState(keys);
}

void IndentKey(UINT key, bool shift = false) {
    BYTE keys[256]{};
    if (shift) keys[VK_SHIFT] = 0x80;
    SetKeyboardState(keys);
    SendMessageW(gEdit, WM_KEYDOWN, key, 1);
    SendMessageW(gEdit, WM_CHAR, key, 1);
    SendMessageW(gEdit, WM_KEYUP, key, 1);
    ZeroMemory(keys, sizeof(keys));
    SetKeyboardState(keys);
}

void CheckBlockIndentation() {
    Check(gIndentSpaces == 4 && (GetMenuState(gIndentMenu, ID_INDENT_FIRST + 3, MF_BYCOMMAND) & MF_CHECKED),
          "four spaces is the default indentation width");
    for (bool wrap : {false, true}) {
        SetWordWrap(wrap);
        const wstring longLine(400, L'a');
        const wstring original = longLine + L"\r  beta\r\rthird";
        Load(L"indent.txt", longLine + L"\r\n  beta\r\n\r\nthird");
        LONG end = static_cast<LONG>(original.find(L"third"));
        Select(2, end);
        IndentKey(VK_TAB);
        const wstring indented = L"    " + longLine + L"\r      beta\r    \rthird";
        Check(GetPositionAlignedEditText() == indented,
              "Tab indents selected logical lines, including blank lines, once each");
        Check(Selection().cpMin == 6 && Selection().cpMax == end + 12,
              "indent preserves the selection and excludes the next line");
        Check(SendMessageW(gEdit, EM_GETMODIFY, 0, 0) != 0, "indent marks the document modified");
        SendMessageW(gMain, WM_TIMER, kFormatTimer, 0);
        SendMessageW(gEdit, EM_UNDO, 0, 0);
        Check(GetPositionAlignedEditText() == original, "one undo reverses the entire block indent");
        SendMessageW(gEdit, EM_REDO, 0, 0);
        Check(GetPositionAlignedEditText() == indented, "one redo restores the entire block indent");
        Select(6, end + 12);
        IndentKey(VK_TAB, true);
        Check(GetPositionAlignedEditText() == original && Selection().cpMin == 2 && Selection().cpMax == end,
              "Shift+Tab reverses indentation and keeps the same lines selected");
    }

    SendMessageW(gMain, WM_COMMAND, ID_INDENT_FIRST + 1, 0);
    Check(gIndentSpaces == 2 && (GetMenuState(gIndentMenu, ID_INDENT_FIRST + 1, MF_BYCOMMAND) & MF_CHECKED) &&
          !(GetMenuState(gIndentMenu, ID_INDENT_FIRST + 3, MF_BYCOMMAND) & MF_CHECKED),
          "Options changes the indentation width and radio check");
    Load(L"indent.txt", L"a\r\n b\r\n    c\r\n\td");
    Select(0, -1);
    IndentKey(VK_TAB, true);
    Check(GetPositionAlignedEditText() == L"a\rb\r  c\r\td", "outdent removes up to the configured number of leading spaces only");
    IndentKey(VK_TAB);
    Check(GetPositionAlignedEditText() == L"  a\r  b\r    c\r  \td", "next Tab uses the configured width");
    Load(L"indent.txt", L"alpha");
    Select(0, 5);
    IndentKey(VK_TAB, true);
    Check(GetPositionAlignedEditText() == L"alpha" && !SendMessageW(gEdit, EM_GETMODIFY, 0, 0),
          "outdent without leading spaces leaves the document unmodified");
    Check(Selection().cpMin == 0 && Selection().cpMax == 5, "no-op outdent preserves selection");
    SendMessageW(gMain, WM_COMMAND, ID_INDENT_FIRST + 3, 0);

    Load(L"indent.txt", L"alpha\r\nbeta");
    Select(9, 9);
    for (int i = 0; i < 7; ++i) ShiftKey(VK_LEFT);
    Check(Selection().cpMin == 2 && Selection().cpMax == 9, "create a backward block selection");
    IndentKey(VK_TAB);
    Check(Selection().cpMin == 6 && Selection().cpMax == 17, "indent keeps backward selection endpoints");
    ShiftKey(VK_LEFT);
    Check(Selection().cpMin == 5 && Selection().cpMax == 17, "indent preserves the backward selection anchor");
    CheckWhite("block indentation leaves text white");

    Load(L"indent.txt", L"alpha");
    Select(5, 5);
    IndentKey(VK_TAB);
    Check(GetPositionAlignedEditText() == L"alpha\t", "Tab at a caret still inserts a tab character");
}

void CheckSpaceIndentation() {
    SendMessageW(gMain, WM_COMMAND, ID_INDENT_FIRST + 7, 0);
    for (bool wrap : {false, true}) {
        SetWordWrap(wrap);
        const wstring longLine(400, L'a');
        const wstring original = longLine + L"\r beta\r\rthird";
        Load(L"indent.txt", longLine + L"\r\n beta\r\n\r\nthird");
        const LONG end = static_cast<LONG>(original.find(L"third"));
        Select(2, end);
        IndentKey(VK_SPACE);
        const wstring indented = L" " + longLine + L"\r  beta\r \rthird";
        Check(GetPositionAlignedEditText() == indented && gIndentSpaces == 8,
              "Space indents each selected logical line by one space independently of Tab width");
        Check(Selection().cpMin == 3 && Selection().cpMax == end + 3,
              "Space preserves selection across wrapped and blank lines and excludes the following line");
        IndentKey(VK_SPACE);
        Check(GetPositionAlignedEditText() == L"  " + longLine + L"\r   beta\r  \rthird",
              "repeated Space indents the same block again");
        IndentKey(VK_SPACE, true);
        Check(GetPositionAlignedEditText() == indented, "Shift+Space removes exactly one leading space per line");
        IndentKey(VK_SPACE, true);
        Check(GetPositionAlignedEditText() == original && Selection().cpMin == 2 && Selection().cpMax == end,
              "repeated Shift+Space restores the original block and selection");
        SendMessageW(gMain, WM_TIMER, kFormatTimer, 0);
        SendMessageW(gEdit, EM_UNDO, 0, 0);
        Check(GetPositionAlignedEditText() == indented, "one undo reverses an entire one-space outdent");
        SendMessageW(gEdit, EM_REDO, 0, 0);
        Check(GetPositionAlignedEditText() == original, "one redo restores an entire one-space outdent");
    }

    Load(L"indent.txt", L"a\r\n  b\r\n\tc");
    Select(0, -1);
    IndentKey(VK_SPACE, true);
    Check(GetPositionAlignedEditText() == L"a\r b\r\tc", "Shift+Space preserves lines without a leading space");
    Load(L"indent.txt", L" ");
    Select(0, 1);
    IndentKey(VK_SPACE, true);
    Check(GetPositionAlignedEditText().empty(), "Shift+Space consumes its character even if the selection becomes empty");
    Load(L"indent.txt", L"alpha");
    Select(1, 4);
    SendMessageW(gEdit, WM_CHAR, L' ', 1);
    Check(GetPositionAlignedEditText() == L" alpha" && Selection().cpMin == 2 && Selection().cpMax == 5,
          "character-only Space indents a partial-line selection");
    Select(6, 6);
    IndentKey(VK_SPACE);
    IndentKey(VK_SPACE, true);
    Check(GetPositionAlignedEditText() == L" alpha  ", "Space and Shift+Space insert ordinary spaces at a caret");
    CheckWhite("one-space indentation leaves editor text white");
    SendMessageW(gMain, WM_COMMAND, ID_INDENT_FIRST + 3, 0);
}

void CheckIndentSettings() {
    wchar_t tempPath[MAX_PATH]{}, directory[MAX_PATH]{};
    bool created = GetTempPathW(MAX_PATH, tempPath) &&
                   GetTempFileNameW(tempPath, L"Nxf", 0, directory) &&
                   DeleteFileW(directory) && CreateDirectoryW(directory, nullptr);
    Check(created, "create isolated indentation settings directory");
    if (!created) return;
    gDataDir = directory;
    LoadIndentWidth();
    Check(gIndentSpaces == 4, "missing settings use the four-space default");
    SendMessageW(gMain, WM_COMMAND, ID_INDENT_FIRST + 7, 0);
    gIndentSpaces = 4;
    LoadIndentWidth();
    Check(gIndentSpaces == 8, "indentation width survives saving and reloading settings");
    const wstring path = DataFile(L"settings.ini");
    WritePrivateProfileStringW(L"Editor", L"IndentSpaces", L"0", path.c_str());
    LoadIndentWidth();
    Check(gIndentSpaces == 4, "invalid saved width falls back to four spaces");
    DeleteFileW(path.c_str());
    RemoveDirectoryW(directory);
    gDataDir.clear();
    SendMessageW(gMain, WM_COMMAND, ID_INDENT_FIRST + 3, 0);
}

LPARAM CharacterPoint(LONG character) {
    POINTL point{};
    SendMessageW(gEdit, EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&point), character);
    return MAKELPARAM(point.x, point.y + 3);
}

void CheckSelectionContinuity() {
    // Show the control on the private desktop for native Shift+click and
    // scrolling tests, without touching the user's desktop or input.
    ShowWindow(gMain, SW_SHOWNOACTIVATE);
    SetFocus(gEdit);
    wstring text;
    for (int i = 0; i < 80; ++i) text += wstring(160, L'a') + L"\r\n";
    for (bool wrap : {false, true}) {
        SetWordWrap(wrap);
        Load(L"selection.txt", text);
        std::printf("Selection with wrap %s\n", wrap ? "on" : "off");
        for (UINT key : {VK_UP, VK_DOWN}) {
            LONG anchor = static_cast<LONG>(SendMessageW(gEdit, EM_LINEINDEX, 40, 0)) + 5;
            Select(anchor, anchor);
            SendMessageW(gEdit, EM_SCROLLCARET, 0, 0);
            bool grows = true;
            LONG previous = 0;
            for (int step = 0; step < 35; ++step) {
                ShiftKey(key);
                CHARRANGE before = Selection();
                // Model a pause between keystrokes, including while scrolled.
                SendMessageW(gMain, WM_TIMER, kFormatTimer, 0);
                CHARRANGE after = Selection();
                LONG length = after.cpMax - after.cpMin;
                grows &= before.cpMin == after.cpMin && before.cpMax == after.cpMax &&
                         length > previous &&
                         (key == VK_UP ? after.cpMax == anchor : after.cpMin == anchor);
                previous = length;
            }
            Check(grows, key == VK_UP ? "Shift+Up keeps its anchor across formatting and scrolling"
                                     : "Shift+Down keeps its anchor across formatting and scrolling");
        }

        Select(0, 0);
        SendMessageW(gEdit, EM_SCROLLCARET, 0, 0);
        LONG anchor = static_cast<LONG>(SendMessageW(gEdit, EM_LINEINDEX, 12, 0)) + 5;
        LONG target = static_cast<LONG>(SendMessageW(gEdit, EM_LINEINDEX, 5, 0)) + 5;
        LPARAM endPoint = CharacterPoint(target);
        Select(anchor, anchor);
        BYTE keys[256]{};
        keys[VK_SHIFT] = 0x80;
        SetKeyboardState(keys);
        SendMessageW(gEdit, WM_LBUTTONDOWN, MK_SHIFT | MK_LBUTTON, endPoint);
        SendMessageW(gEdit, WM_LBUTTONUP, MK_SHIFT, endPoint);
        ZeroMemory(keys, sizeof(keys));
        SetKeyboardState(keys);
        CHARRANGE clicked = Selection();
        Check(clicked.cpMin == target && clicked.cpMax == anchor,
              "Shift+click selects upward from the caret");
        SendMessageW(gMain, WM_TIMER, kFormatTimer, 0);
        ShiftKey(VK_UP);
        CHARRANGE extended = Selection();
        Check(extended.cpMax == anchor && extended.cpMin < target,
              "Shift+Up continues an upward Shift+click selection");
    }
    ShowWindow(gMain, SW_HIDE);
}

void ControlKey(UINT key) {
    BYTE keys[256]{};
    keys[VK_CONTROL] = 0x80;
    SetKeyboardState(keys);
    SendMessageW(gEdit, WM_KEYDOWN, key, 1);
    ZeroMemory(keys, sizeof(keys));
    SetKeyboardState(keys);
}

wstring ClipboardText() {
    if (!OpenClipboard(gEdit)) return L"";
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    const wchar_t* value = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr;
    wstring text = value ? value : L"";
    if (value) GlobalUnlock(data);
    CloseClipboard();
    return text;
}

void CheckClipboardFeedback() {
    Load(L"clipboard.txt", L"alpha beta");
    Select(0, 5);
    ControlKey('C');
    Check(ClipboardText() == L"alpha" && gStatusText[0] == L"Text copied",
          "Ctrl+C copies selected text and shows feedback");
    Check(Selection().cpMin == 0 && Selection().cpMax == 5,
          "copy preserves selection");
    SendMessageW(gMain, WM_TIMER, kNoticeTimer, 0);
    Check(gStatusText[0] == L"Ready", "clipboard notice restores status");

    SendMessageW(gMain, WM_COMMAND, ID_EDIT_COPY, 0);
    Check(ClipboardText() == L"alpha" && gStatusText[0] == L"Text copied",
          "context menu Copy uses the editor command path");
    ControlKey('X');
    Check(GetPositionAlignedEditText() == L" beta" && gStatusText[0] == L"Text cut",
          "Ctrl+X cuts text and shows feedback");
    ControlKey('V');
    Check(GetPositionAlignedEditText() == L"alpha beta" && gStatusText[0] == L"Text pasted",
          "Ctrl+V pastes text and shows feedback");

    ShowWindow(gMain, SW_SHOWNOACTIVATE);
    Select(0, 5);
    POINTL point{};
    SendMessageW(gEdit, EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&point), 2);
    SendMessageW(gEdit, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(point.x, point.y + 2));
    Check(Selection().cpMin == 0 && Selection().cpMax == 5,
          "right-click inside selection preserves it");
    gPreserveRightClickSelection = false; // Avoid opening a modal popup in this test.
    ShowWindow(gMain, SW_HIDE);

    NewDocument();
    Load(L"second.txt", L"second tab");
    Select(0, 6);
    SendMessageW(gMain, WM_COMMAND, ID_EDIT_COPY, 0);
    Check(ClipboardText() == L"second" && gStatusText[0] == L"Text copied",
          "copy feedback follows the active tab");
    SelectDocument(0);
    Select(0, 5);
    SendMessageW(gMain, WM_COMMAND, ID_EDIT_COPY, 0);
    Check(ClipboardText() == L"alpha" && gStatusText[0] == L"Text copied",
          "copy feedback works after switching back");
}

void CheckRichTextPaste() {
    // The test's private window station has its own clipboard.
    const wchar_t* pasted = L"orange text, Unicode \u03bb, and 'quotes'";
    HWND source = CreateWindowW(MSFTEDIT_CLASS, pasted, WS_POPUP | ES_MULTILINE,
                                0, 0, 400, 200, nullptr, nullptr, gInstance, nullptr);
    CHARFORMAT2W orange{};
    orange.cbSize = sizeof(orange);
    orange.dwMask = CFM_COLOR | CFM_BOLD;
    orange.crTextColor = RGB(206, 145, 120);
    orange.dwEffects = CFE_BOLD;
    SendMessageW(source, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&orange));
    IRichEditOle* sourceOle = nullptr;
    IDataObject* data = nullptr;
    SendMessageW(source, EM_GETOLEINTERFACE, 0, reinterpret_cast<LPARAM>(&sourceOle));
    CHARRANGE range{0, static_cast<LONG>(wcslen(pasted))};
    HRESULT result = sourceOle ? sourceOle->GetClipboardData(&range, RECO_COPY, &data) : E_FAIL;
    Check(SUCCEEDED(result) && data, "create colored rich-text paste fixture");
    if (data) {
        FORMATETC rich{static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"Rich Text Format")),
                       nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        Check(data->QueryGetData(&rich) == S_OK, "paste fixture offers rich text");
        Check(OleSetClipboard(data) == S_OK, "populate private test clipboard");
        Load(L"README.md", L"prefix ");
        SendMessageW(gMain, WM_COMMAND, ID_EDIT_PASTE, 0);
        Check(GetPositionAlignedEditText() == wstring(L"prefix ") + pasted,
              "paste preserves Unicode text");
        CheckWhite("rich-text paste is immediately white before the formatting timer");
        Select(7, 13);
        CHARFORMAT2W actual{};
        actual.cbSize = sizeof(actual);
        SendMessageW(gEdit, EM_GETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&actual));
        Check(!(actual.dwEffects & CFE_BOLD), "paste strips source formatting");
        SendMessageW(gMain, WM_TIMER, kFormatTimer, 0);
        SendMessageW(gEdit, EM_UNDO, 0, 0);
        Check(GetPositionAlignedEditText() == L"prefix ", "one undo removes pasted text");
        SendMessageW(gEdit, EM_REDO, 0, 0);
        Check(GetPositionAlignedEditText() == wstring(L"prefix ") + pasted, "redo restores pasted text");
        CheckWhite("redo of pasted text stays white");
        for (bool shiftInsert : {false, true}) {
            Load(L"notes.txt", L"");
            BYTE keys[256]{};
            keys[shiftInsert ? VK_SHIFT : VK_CONTROL] = 0x80;
            SetKeyboardState(keys);
            SendMessageW(gEdit, WM_KEYDOWN, shiftInsert ? VK_INSERT : 'V', 0);
            ZeroMemory(keys, sizeof(keys));
            SetKeyboardState(keys);
            Check(GetPositionAlignedEditText() == pasted,
                  shiftInsert ? "Shift+Insert pastes text" : "Ctrl+V pastes text");
            CheckWhite("keyboard paste is immediately white");
        }
        OleSetClipboard(nullptr);
    }
    if (data) data->Release();
    if (sourceOle) sourceOle->Release();
    DestroyWindow(source);
}
} // namespace

int wmain() {
    // Windows clipboards belong to a window station. Isolate the real paste
    // tests from the interactive desktop and the user's clipboard entirely.
    HWINSTA station = CreateWindowStationW(nullptr, 0, WINSTA_ALL_ACCESS, nullptr);
    if (!station || !SetProcessWindowStation(station)) {
        std::printf("Cannot create private test window station: %lu\n", GetLastError());
        return 2;
    }
    HDESK desktop = CreateDesktopW(L"NexusflowTests", nullptr, nullptr, 0,
                                   GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop)) {
        std::printf("Cannot create private test desktop: %lu\n", GetLastError());
        return 2;
    }
    gInstance = GetModuleHandleW(nullptr);
    OleInitialize(nullptr);
    Gdiplus::GdiplusStartupInput startup;
    Gdiplus::GdiplusStartup(&gGdiPlusToken, &startup, nullptr);
    if (!LoadLibraryW(L"Msftedit.dll")) return 2;
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_TAB_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&controls);
    struct WindowClass { const wchar_t* name; WNDPROC proc; };
    for (const auto& entry : {WindowClass{kMainClass, MainProc},
                             WindowClass{kGutterClass, GutterProc},
                             WindowClass{kStatusClass, StatusProc}}) {
        WNDCLASSW wc{};
        wc.hInstance = gInstance;
        wc.lpszClassName = entry.name;
        wc.lpfnWndProc = entry.proc;
        if (!RegisterClassW(&wc)) return 2;
    }
    gDocuments.emplace_back();
    gActive = 0;
    // A hidden, isolated window: never load or save the user's workspace.
    gMain = CreateWindowW(kMainClass, L"White text regression test",
                         WS_OVERLAPPEDWINDOW, 0, 0, 1000, 700,
                         nullptr, nullptr, gInstance, nullptr);
    if (!gMain || !gEdit) return 2;
    RefreshAllTabs();
    SelectDocument(gActive);
    Layout();
    InvalidateRect(gTabs, nullptr, FALSE);
    RECT single{}, singleViewport{};
    TabCtrl_GetItemRect(gTabs, 0, &single);
    GetClientRect(gTabs, &singleViewport);
    Check(TabCtrl_GetItemCount(gTabs) == 1 && TabCtrl_GetCurSel(gTabs) == 0 &&
          single.left >= singleViewport.left && single.right <= singleViewport.right,
          "single restored tab is visible");

    for (int i = 1; i < 5; ++i) gDocuments.emplace_back();
    gActive = 4;
    RefreshAllTabs();
    SelectDocument(gActive);
    RECT first{}, last{}, viewport{};
    TabCtrl_GetItemRect(gTabs, 0, &first);
    TabCtrl_GetItemRect(gTabs, 4, &last);
    GetClientRect(gTabs, &viewport);
    Check(TabCtrl_GetItemCount(gTabs) == 5 && TabCtrl_GetCurSel(gTabs) == 4 &&
          first.left >= viewport.left && last.right <= viewport.right,
          "restored tabs fit with the last tab selected");
    MoveWindow(gMain, 0, 0, 600, 700, TRUE);
    TabCtrl_GetItemRect(gTabs, 4, &last);
    GetClientRect(gTabs, &viewport);
    Check(last.left >= viewport.left && last.right <= viewport.right,
          "last selected tab stays visible when the window narrows");
    gDocuments.resize(1);
    gActive = 0;
    RefreshAllTabs();
    for (int i = 1; i < 5; ++i) gDocuments.emplace_back();
    gActive = 4;
    RefreshAllTabs();
    SelectDocument(gActive);
    TabCtrl_GetItemRect(gTabs, 0, &first);
    TabCtrl_GetItemRect(gTabs, 4, &last);
    GetClientRect(gTabs, &viewport);
    Check(TabCtrl_GetCurSel(gTabs) == 4 && first.left < viewport.left &&
          last.left >= viewport.left && last.right <= viewport.right,
          "overflow startup keeps the last restored tab visible");
    MoveWindow(gMain, 0, 0, 1000, 700, TRUE);
    TabCtrl_GetItemRect(gTabs, 0, &first);
    TabCtrl_GetItemRect(gTabs, 4, &last);
    GetClientRect(gTabs, &viewport);
    Check(first.left >= viewport.left && last.right <= viewport.right,
          "all restored tabs reappear after widening the window");
    gDocuments.resize(1);
    gActive = 0;
    RefreshAllTabs();
    SelectDocument(gActive);

    CheckClipboardFeedback();

    const wstring sample =
        L"# ESP32 Radio KiCad schematic\r\n\r\n"
        L"This package contains `radio_esp32.sch`.\r\n"
        L"## Wiring represented\r\n- GPIO27 -> button -> GND\r\n"
        L"Configure as INPUT_PULLUP in firmware\r\n\r\n"
        L"## Important\r\nNever connect either speaker lead to ground.\r\n"
        L"with b as (select * except (key, register), pl.* from point_list pl)\r\n"
        L"select * from b where device_code = '10901' order by value desc\r\n"
        L"*emphasis* **bold** _under_score_ return True 123 // comment\r\n"
        L"{\"property\": false} <tag> https://example.com\r\n";
    for (const wchar_t* name : {L"notes.txt", L"untitled", L"sample.unknown",
                               L"sample.py", L"sample.pyw", L"sample.json",
                               L"sample.js", L"sample.jsx", L"sample.ts", L"sample.tsx",
                               L"sample.sql", L"README.md", L"sample.markdown",
                               L"sample.yaml", L"sample.yml", L"sample.html",
                               L"sample.htm", L"sample.css", L"README.MD"}) {
        Load(name, sample);
        std::printf("File: %ls\n", name);
        CheckWhite("all characters stay white regardless of file extension");
        SendMessageW(gMain, WM_TIMER, kFormatTimer, 0);
        CheckWhite("deferred formatting cannot restore syntax colors");
    }

    Load(L"sample.py", L"return 'value'");
    Check(SelectionColor() == kWhite, "insertion color after a completed string is white");
    SendMessageW(gEdit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L" plain words"));
    CheckWhite("typing after quoted text is immediately white");

    Load(L"sample.py", L"return");
    Check(SelectionColor() == kWhite, "insertion color after a keyword is white");
    SendMessageW(gEdit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L" ordinary words"));
    CheckWhite("typing after keywords is immediately white");

    Load(L"sample.py", L"return 'value'");
    SendMessageW(gEdit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L" tail"));
    const wstring before = GetPositionAlignedEditText();
    Select(2, 10);
    POINT scrollBefore{};
    SendMessageW(gEdit, EM_GETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&scrollBefore));
    ApplyEditorFormatting();
    CHARRANGE selection{};
    POINT scrollAfter{};
    SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    SendMessageW(gEdit, EM_GETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&scrollAfter));
    Check(GetPositionAlignedEditText() == before && selection.cpMin == 2 && selection.cpMax == 10 &&
          scrollBefore.x == scrollAfter.x && scrollBefore.y == scrollAfter.y &&
          SendMessageW(gEdit, EM_GETMODIFY, 0, 0),
          "formatting preserves text, selection, scroll, and modified state");
    CheckWhite("selected text stays white");
    SendMessageW(gEdit, EM_UNDO, 0, 0);
    Check(GetPositionAlignedEditText() == L"return 'value'", "undo reverts typing, not formatting");
    SendMessageW(gEdit, EM_REDO, 0, 0);
    Check(GetPositionAlignedEditText() == before, "redo restores typing");

    gDocuments.emplace_back();
    gDocuments.back().text = L"Plain words with 'quotes', *stars*, and underscores_here.";
    SelectDocument(1);
    CheckWhite("switching tabs keeps text white");
    SelectDocument(0);
    CheckWhite("returning to a source-code tab keeps text white");
    Load(L"notes.txt", L"");
    Check(SelectionColor() == kWhite, "empty Plain Text document starts white");
    SendMessageW(gEdit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L"plain words"));
    ApplyEditorFormatting();
    CheckWhite("typing in Plain Text stays white");

    for (bool wrap : {false, true}) {
        SetWordWrap(wrap);
        Load(L"sample.py", wstring(400, L'a') + L"\r\nreturn 'value'\r\nordinary words");
        CheckWhite(wrap ? "white text with wrapping enabled" : "white text with wrapping disabled");
    }

    Load(L"notes.txt", sample);
    gDocuments[gActive].name = L"README.md";
    ApplyEditorFormatting();
    Check(FileType(gDocuments[gActive]) == L"Markdown", "renaming still updates file-type detection");
    CheckWhite("renaming to Markdown cannot enable syntax colors");
    gDocuments[gActive].path = L"C:\\sample.sql";
    ApplyEditorFormatting();
    Check(FileType(gDocuments[gActive]) == L"SQL", "saved path still determines file type");
    CheckWhite("saving under a source-code extension cannot enable syntax colors");

    Load(L"notes.txt", L"first\r\nsecond\r\nthird");
    Select(7, 7);
    ApplyEditorFormatting();
    bool backgroundsMatch = true;
    for (LONG position : {0, 6, 13}) {
        Select(position, position + 1);
        CHARFORMAT2W format{};
        format.cbSize = sizeof(format);
        SendMessageW(gEdit, EM_GETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&format));
        backgroundsMatch &= (format.dwMask & CFM_BACKCOLOR) &&
            format.crBackColor == (position == 6 ? RGB(40, 40, 40) : RGB(30, 30, 30));
    }
    Check(backgroundsMatch, "independent formatting ranges highlight only the current row");

    CheckSelectionContinuity();
    CheckBlockIndentation();
    CheckSpaceIndentation();
    CheckIndentSettings();
    CheckRichTextPaste();

    DestroyWindow(gMain);
    Gdiplus::GdiplusShutdown(gGdiPlusToken);
    OleUninitialize();
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
