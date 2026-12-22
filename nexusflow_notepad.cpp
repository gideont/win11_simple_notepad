#define _WIN32_WINNT 0x0601
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <richole.h>
#include <tom.h>
#include <shellapi.h>
#include <gdiplus.h>

#include "generated/version_info.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cwctype>
#include <string>
#include <utility>
#include <vector>

using std::wstring;
using std::vector;

namespace {

constexpr wchar_t kProduct[] = L"Nexusflow Notepad";
constexpr wchar_t kVersion[] = NEXUSFLOW_VERSION_WTEXT;
constexpr wchar_t kMainClass[] = L"NexusflowNotepadWindow";
constexpr wchar_t kGutterClass[] = L"NexusflowNotepadGutter";
constexpr wchar_t kStatusClass[] = L"NexusflowNotepadStatus";
constexpr IID kTextDocumentIid = {0x8CC497C0, 0xA1DF, 0x11CE,
                                  {0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D}};
constexpr int kMinWidth = 700;
constexpr int kMinHeight = 450;
constexpr int kStatusHeight = 20;
constexpr UINT_PTR kFormatTimer = 1;
constexpr COLORREF kEditorTextColor = RGB(220, 220, 220);
constexpr UINT_PTR kNoticeTimer = 2;
constexpr int kDefaultIndentSpaces = 4;
constexpr int kMaxIndentSpaces = 16;

enum CommandId {
    ID_FILE_NEW = 100, ID_FILE_OPEN, ID_FILE_SAVE, ID_FILE_SAVE_AS,
    ID_FILE_CLOSE, ID_FILE_EXIT, ID_RECENT_CLEAR, ID_RECENT_FIRST = 150,
    ID_EDIT_UNDO = 200, ID_EDIT_REDO, ID_EDIT_CUT, ID_EDIT_COPY,
    ID_EDIT_PASTE, ID_EDIT_SELECT_ALL, ID_EDIT_FIND, ID_EDIT_REPLACE,
    ID_EDIT_GOTO,
    ID_HELP_SHORTCUTS = 300, ID_HELP_ABOUT,
    ID_FIND_TEXT = 400, ID_REPLACE_TEXT, ID_FIND_PREV, ID_FIND_NEXT,
    ID_REPLACE_ONE, ID_REPLACE_ALL, ID_FIND_CLOSE, ID_KEEP_INDENT,
    ID_WORD_WRAP, ID_EDIT_DELETE, ID_INDENT_FIRST = 600,
    ID_INDENT_LAST = ID_INDENT_FIRST + kMaxIndentSpaces - 1
};

enum class Encoding : uint32_t { Utf8, Utf8Bom, Windows1252 };

struct Document {
    wstring path;
    wstring name = L"untitled";
    wstring text;
    bool modified = false;
    Encoding encoding = Encoding::Utf8;
    LONG selStart = 0;
    LONG selEnd = 0;
    int firstLine = 0;
    int hScroll = 0;
};

HINSTANCE gInstance = nullptr;
HWND gMain = nullptr, gTabs = nullptr, gEdit = nullptr, gGutter = nullptr;
HWND gStatus = nullptr, gFindBar = nullptr, gFindText = nullptr;
HWND gTabScroller = nullptr, gTabTooltips = nullptr;
HWND gReplaceText = nullptr, gRename = nullptr;
HMENU gRecentMenu = nullptr, gHelpMenu = nullptr, gOptionsMenu = nullptr;
HMENU gIndentMenu = nullptr;
HFONT gUiFont = nullptr, gEditorFont = nullptr, gStatusFont = nullptr;
HBRUSH gDarkBrush = nullptr, gFindBrush = nullptr;
HICON gAppIcon = nullptr, gSmallIcon = nullptr;
ULONG_PTR gGdiPlusToken = 0;
WNDPROC gTabOriginal = nullptr, gRenameOriginal = nullptr;
vector<Document> gDocuments;
vector<wstring> gRecent;
int gActive = -1;
bool gLoading = false, gFindReplaceMode = false;
bool gWordWrap = true, gKeepIndent = false;
int gIndentSpaces = kDefaultIndentSpaces;
bool gExiting = false;
bool gMouseSelecting = false;
bool gSuppressReturnChar = false;
WPARAM gSuppressedIndentChar = 0;
bool gNewTabPressed = false;
bool gNewTabHover = false;
int gScrollHover = -1, gScrollPressed = -1;
bool gPreserveRightClickSelection = false;
unsigned long gEditChangeSerial = 0;
int gClipboardOperationDepth = 0;
RECT gNewTabRect{};
wstring gStatusText[4] = {L"Ready", L"", L"", L""};
int gStatusParts[4] = {0, 0, 0, -1};
int gDragTab = -1;
int gHoverTab = -1;
int gDropTab = -1;
int gDragOffsetX = 0;
bool gTabDragging = false;
int gWheelRemainder = 0;
POINT gDragStart{};
POINT gDragPoint{};
wstring gDataDir;

// Keep rich-text mode for the current-line background, but accept only plain
// text through RichEdit's shared paste/drop path (including keyboard shortcuts).
class PlainTextCallback final : public IRichEditOleCallback {
    LONG references_ = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** result) override {
        if (!result) return E_POINTER;
        *result = nullptr;
        if (iid != IID_IUnknown && iid != IID_IRichEditOleCallback) return E_NOINTERFACE;
        *result = static_cast<IRichEditOleCallback*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&references_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG remaining = InterlockedDecrement(&references_);
        if (!remaining) delete this;
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE GetNewStorage(LPSTORAGE*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetInPlaceContext(LPOLEINPLACEFRAME*, LPOLEINPLACEUIWINDOW*,
                                                LPOLEINPLACEFRAMEINFO) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE ShowContainerUI(BOOL) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE QueryInsertObject(LPCLSID, LPSTORAGE, LONG) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DeleteObject(LPOLEOBJECT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE QueryAcceptData(LPDATAOBJECT data, CLIPFORMAT* format,
                                              DWORD, BOOL, HGLOBAL) override {
        if (!data || !format) return E_POINTER;
        for (CLIPFORMAT plain : {CF_UNICODETEXT, CF_TEXT, CF_OEMTEXT}) {
            FORMATETC request{plain, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
            if (data->QueryGetData(&request) == S_OK) {
                *format = plain;
                return S_OK;
            }
        }
        return DV_E_FORMATETC;
    }
    HRESULT STDMETHODCALLTYPE ContextSensitiveHelp(BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetClipboardData(CHARRANGE*, DWORD, LPDATAOBJECT*) override {
        return E_NOTIMPL; // Use RichEdit's standard copy/cut implementation.
    }
    HRESULT STDMETHODCALLTYPE GetDragDropEffect(BOOL dragging, DWORD keys, LPDWORD effect) override {
        if (!effect) return E_POINTER;
        if (dragging) *effect = DROPEFFECT_COPY | DROPEFFECT_MOVE;
        else *effect = (keys & MK_CONTROL) ? DROPEFFECT_COPY : DROPEFFECT_MOVE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetContextMenu(WORD, LPOLEOBJECT, CHARRANGE*, HMENU*) override {
        return E_NOTIMPL;
    }
};

wstring Trim(wstring value) {
    while (!value.empty() && iswspace(value.front())) value.erase(value.begin());
    while (!value.empty() && iswspace(value.back())) value.pop_back();
    return value;
}

wstring BaseName(const wstring& path) {
    const size_t at = path.find_last_of(L"\\/");
    return at == wstring::npos ? path : path.substr(at + 1);
}

wstring Extension(const Document& doc) {
    const wstring source = doc.path.empty() ? doc.name : doc.path;
    const size_t slash = source.find_last_of(L"\\/");
    const size_t dot = source.find_last_of(L'.');
    if (dot == wstring::npos || (slash != wstring::npos && dot < slash)) return L"";
    wstring ext = source.substr(dot);
    std::transform(ext.begin(), ext.end(), ext.begin(), towlower);
    return ext;
}

wstring FileType(const Document& doc) {
    const wstring ext = Extension(doc);
    if (ext == L".py" || ext == L".pyw") return L"Python";
    if (ext == L".json") return L"JSON";
    if (ext == L".js" || ext == L".jsx") return L"JavaScript";
    if (ext == L".ts" || ext == L".tsx") return L"TypeScript";
    if (ext == L".sql") return L"SQL";
    if (ext == L".md" || ext == L".markdown") return L"Markdown";
    if (ext == L".yaml" || ext == L".yml") return L"YAML";
    if (ext == L".html" || ext == L".htm") return L"HTML";
    if (ext == L".css") return L"CSS";
    return L"Plain Text";
}

wstring EncodingName(Encoding encoding) {
    if (encoding == Encoding::Utf8Bom) return L"UTF-8 BOM";
    if (encoding == Encoding::Windows1252) return L"Windows-1252";
    return L"UTF-8";
}

wstring FullPath(const wstring& input) {
    DWORD size = GetFullPathNameW(input.c_str(), 0, nullptr, nullptr);
    if (!size) return input;
    vector<wchar_t> buffer(size + 1);
    if (!GetFullPathNameW(input.c_str(), static_cast<DWORD>(buffer.size()), buffer.data(), nullptr)) return input;
    return buffer.data();
}

bool SamePath(const wstring& a, const wstring& b) {
    return _wcsicmp(FullPath(a).c_str(), FullPath(b).c_str()) == 0;
}

wstring Lower(wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), towlower);
    return value;
}

wstring WinError(DWORD error = GetLastError()) {
    wchar_t* raw = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                   FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, 0,
                   reinterpret_cast<wchar_t*>(&raw), 0, nullptr);
    wstring result = raw ? Trim(raw) : L"Unknown error";
    if (raw) LocalFree(raw);
    return result;
}

wstring Utf8ToWide(const char* data, int size, bool strict, bool* ok = nullptr) {
    DWORD flags = strict ? MB_ERR_INVALID_CHARS : 0;
    int count = MultiByteToWideChar(CP_UTF8, flags, data, size, nullptr, 0);
    if (ok) *ok = count > 0 || size == 0;
    if (count <= 0) return L"";
    wstring result(static_cast<size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, flags, data, size, result.data(), count);
    return result;
}

wstring CodePageToWide(const char* data, int size, UINT codePage) {
    int count = MultiByteToWideChar(codePage, 0, data, size, nullptr, 0);
    if (count <= 0) return L"";
    wstring result(static_cast<size_t>(count), L'\0');
    MultiByteToWideChar(codePage, 0, data, size, result.data(), count);
    return result;
}

vector<uint8_t> WideToBytes(const wstring& value, Encoding encoding) {
    UINT cp = encoding == Encoding::Windows1252 ? 1252 : CP_UTF8;
    int count = WideCharToMultiByte(cp, 0, value.data(), static_cast<int>(value.size()),
                                    nullptr, 0, nullptr, nullptr);
    vector<uint8_t> result;
    if (encoding == Encoding::Utf8Bom) result = {0xEF, 0xBB, 0xBF};
    size_t offset = result.size();
    result.resize(offset + std::max(0, count));
    if (count) WideCharToMultiByte(cp, 0, value.data(), static_cast<int>(value.size()),
                                   reinterpret_cast<char*>(result.data() + offset), count,
                                   nullptr, nullptr);
    return result;
}

bool ReadWholeFile(const wstring& path, vector<uint8_t>& data, wstring& error) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) { error = WinError(); return false; }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart > 256LL * 1024 * 1024) {
        error = size.QuadPart > 256LL * 1024 * 1024 ? L"The file is larger than 256 MB." : WinError();
        CloseHandle(file); return false;
    }
    data.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    bool ok = data.empty() || ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &read, nullptr);
    CloseHandle(file);
    if (!ok || read != data.size()) { error = WinError(); return false; }
    return true;
}

bool WriteWholeFile(const wstring& path, const vector<uint8_t>& data, wstring& error) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) { error = WinError(); return false; }
    DWORD written = 0;
    bool ok = data.empty() || WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    if (ok) ok = FlushFileBuffers(file) != FALSE;
    DWORD last = GetLastError();
    CloseHandle(file);
    if (!ok || written != data.size()) { error = WinError(last); return false; }
    return true;
}

wstring GetEditText() {
    int length = GetWindowTextLengthW(gEdit);
    wstring value(static_cast<size_t>(length) + 1, L'\0');
    GetWindowTextW(gEdit, value.data(), length + 1);
    value.resize(static_cast<size_t>(length));
    return value;
}

wstring GetPositionAlignedEditText() {
    // RichEdit character positions count its raw paragraph marks. Avoid CRLF
    // expansion here so these offsets stay aligned with EM_LINEINDEX.
    GETTEXTLENGTHEX lengthRequest{GTL_PRECISE | GTL_NUMCHARS, 1200};
    LRESULT length = SendMessageW(gEdit, EM_GETTEXTLENGTHEX,
                                  reinterpret_cast<WPARAM>(&lengthRequest), 0);
    if (length < 0) return L"";
    wstring value(static_cast<size_t>(length) + 1, L'\0');
    GETTEXTEX textRequest{static_cast<DWORD>(value.size() * sizeof(wchar_t)),
                          GT_RAWTEXT, 1200, nullptr, nullptr};
    LRESULT copied = SendMessageW(gEdit, EM_GETTEXTEX,
                                  reinterpret_cast<WPARAM>(&textRequest),
                                  reinterpret_cast<LPARAM>(value.data()));
    value.resize(static_cast<size_t>(std::max<LRESULT>(0, copied)));
    return value;
}

vector<LONG> LogicalLineStarts(const wstring& text) {
    vector<LONG> starts{0};
    for (size_t i = 0; i < text.size();) {
        if (text[i] == L'\r' || text[i] == L'\n') {
            wchar_t first = text[i++];
            if (first == L'\r' && i < text.size() && text[i] == L'\n') ++i;
            starts.push_back(static_cast<LONG>(i));
        } else {
            ++i;
        }
    }
    return starts;
}

int LogicalLineFromPosition(const vector<LONG>& starts, LONG position) {
    auto after = std::upper_bound(starts.begin(), starts.end(), std::max<LONG>(0, position));
    return static_cast<int>(std::max<std::ptrdiff_t>(0, after - starts.begin() - 1));
}

void SetEditText(const wstring& value) {
    SetWindowTextW(gEdit, value.c_str());
}

void Notice(const wstring& text) {
    SendMessageW(gStatus, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(text.c_str()));
    KillTimer(gMain, kNoticeTimer);
    SetTimer(gMain, kNoticeTimer, 3000, nullptr);
}

bool HasSelection() {
    CHARRANGE selection{};
    SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    return selection.cpMin != selection.cpMax;
}

bool CanPasteText() {
    return IsClipboardFormatAvailable(CF_UNICODETEXT) ||
           IsClipboardFormatAvailable(CF_TEXT) ||
           IsClipboardFormatAvailable(CF_OEMTEXT);
}

void ShowEditorContextMenu(HWND edit, LPARAM position) {
    const bool selected = HasSelection();
    const bool writable = !(SendMessageW(edit, EM_GETOPTIONS, 0, 0) & ECO_READONLY);
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    auto add = [&](UINT id, const wchar_t* label, bool enabled) {
        AppendMenuW(menu, MF_STRING | (enabled ? MF_ENABLED : MF_GRAYED), id, label);
    };
    add(ID_EDIT_UNDO, L"&Undo\tCtrl+Z", writable && SendMessageW(edit, EM_CANUNDO, 0, 0));
    add(ID_EDIT_REDO, L"&Redo\tCtrl+Y", writable && SendMessageW(edit, EM_CANREDO, 0, 0));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    add(ID_EDIT_CUT, L"Cu&t\tCtrl+X", writable && selected);
    add(ID_EDIT_COPY, L"&Copy\tCtrl+C", selected);
    add(ID_EDIT_PASTE, L"&Paste\tCtrl+V", writable && CanPasteText());
    add(ID_EDIT_DELETE, L"&Delete\tDel", writable && selected);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    add(ID_EDIT_SELECT_ALL, L"Select &All\tCtrl+A", GetWindowTextLengthW(edit) > 0);
    POINT point{GET_X_LPARAM(position), GET_Y_LPARAM(position)};
    if (position == -1) {
        CHARRANGE selection{};
        SendMessageW(edit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
        POINTL caret{};
        SendMessageW(edit, EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&caret), selection.cpMax);
        point = {caret.x, caret.y};
        ClientToScreen(edit, &point);
    }
    UINT command = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                    point.x, point.y, gMain, nullptr);
    DestroyMenu(menu);
    if (command) SendMessageW(gMain, WM_COMMAND, command, 0);
}

void UpdateStatus();
void ApplyEditorFormatting();
void SelectDocument(int index);
bool CloseDocument(int index);
void NewDocument();
void Layout();
LRESULT CALLBACK RenameProc(HWND, UINT, WPARAM, LPARAM);
void DrawTab(const DRAWITEMSTRUCT*);
void EnsureTabScroller();
void UpdateTabTooltips();

void SaveEditState() {
    if (gActive < 0 || gActive >= static_cast<int>(gDocuments.size())) return;
    Document& doc = gDocuments[gActive];
    doc.text = GetEditText();
    CHARRANGE range{};
    SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&range));
    doc.selStart = range.cpMin;
    doc.selEnd = range.cpMax;
    doc.firstLine = static_cast<int>(SendMessageW(gEdit, EM_GETFIRSTVISIBLELINE, 0, 0));
    SCROLLINFO info{};
    info.cbSize = sizeof(info);
    info.fMask = SIF_POS;
    if (GetScrollInfo(gEdit, SB_HORZ, &info)) doc.hScroll = info.nPos;
}

wstring TabLabel(const Document& doc) {
    return doc.name + (doc.modified ? L" *" : L"");
}

void RefreshTab(int index) {
    if (index < 0 || index >= static_cast<int>(gDocuments.size())) return;
    TCITEMW item{};
    item.mask = TCIF_TEXT;
    wstring label = TabLabel(gDocuments[index]);
    item.pszText = label.data();
    TabCtrl_SetItem(gTabs, index, &item);
    InvalidateRect(gTabs, nullptr, FALSE);
}

void UpdateTitle() {
    if (gActive < 0) return;
    const Document& doc = gDocuments[gActive];
    wstring title = doc.name + (doc.modified ? L" *" : L"") + L" - " + kProduct;
    SetWindowTextW(gMain, title.c_str());
}

void RefreshAllTabs() {
    TabCtrl_DeleteAllItems(gTabs);
    for (size_t i = 0; i < gDocuments.size(); ++i) {
        TCITEMW item{}; item.mask = TCIF_TEXT;
        wstring label = TabLabel(gDocuments[i]); item.pszText = label.data();
        TabCtrl_InsertItem(gTabs, static_cast<int>(i), &item);
    }
    if (gActive >= 0) TabCtrl_SetCurSel(gTabs, gActive);
    if (gStatus) Layout();
}

void AddRecent(const wstring& input) {
    const wstring path = FullPath(input);
    gRecent.erase(std::remove_if(gRecent.begin(), gRecent.end(), [&](const wstring& p) {
        return SamePath(p, path);
    }), gRecent.end());
    gRecent.insert(gRecent.begin(), path);
    if (gRecent.size() > 10) gRecent.resize(10);
}

wstring DataFile(const wchar_t* name) { return gDataDir + L"\\" + name; }

void EnsureDataDirectory() {
    wchar_t path[MAX_PATH]{};
    DWORD count = GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH);
    if (!count || count >= MAX_PATH) GetTempPathW(MAX_PATH, path);
    gDataDir = wstring(path) + L"\\Nexusflow Notepad";
    CreateDirectoryW(gDataDir.c_str(), nullptr);
}

void LoadIndentWidth() {
    UINT spaces = GetPrivateProfileIntW(L"Editor", L"IndentSpaces", kDefaultIndentSpaces,
                                        DataFile(L"settings.ini").c_str());
    gIndentSpaces = spaces >= 1 && spaces <= kMaxIndentSpaces
        ? static_cast<int>(spaces) : kDefaultIndentSpaces;
}

void SetIndentWidth(int spaces) {
    gIndentSpaces = spaces;
    CheckMenuRadioItem(gIndentMenu, ID_INDENT_FIRST, ID_INDENT_LAST,
                       ID_INDENT_FIRST + spaces - 1, MF_BYCOMMAND);
    if (!gDataDir.empty() &&
        !WritePrivateProfileStringW(L"Editor", L"IndentSpaces", std::to_wstring(spaces).c_str(),
                                    DataFile(L"settings.ini").c_str()))
        Notice(L"Could not save indentation setting");
}

void SaveRecent() {
    wstring joined;
    for (const auto& path : gRecent) joined += path + L"\r\n";
    wstring ignored;
    WriteWholeFile(DataFile(L"recent.txt"), WideToBytes(joined, Encoding::Utf8), ignored);
}

void LoadRecent() {
    vector<uint8_t> bytes; wstring ignored;
    if (!ReadWholeFile(DataFile(L"recent.txt"), bytes, ignored)) return;
    wstring text = Utf8ToWide(reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()), false);
    size_t start = 0;
    while (start < text.size() && gRecent.size() < 10) {
        size_t end = text.find_first_of(L"\r\n", start);
        wstring path = text.substr(start, end == wstring::npos ? wstring::npos : end - start);
        if (!path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES &&
            !(GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_DIRECTORY)) gRecent.push_back(path);
        if (end == wstring::npos) break;
        start = text.find_first_not_of(L"\r\n", end);
        if (start == wstring::npos) break;
    }
}

void RebuildRecentMenu() {
    while (GetMenuItemCount(gRecentMenu) > 0) DeleteMenu(gRecentMenu, 0, MF_BYPOSITION);
    vector<wstring> valid;
    for (const auto& path : gRecent) {
        DWORD attr = GetFileAttributesW(path.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) valid.push_back(path);
    }
    gRecent = valid;
    if (gRecent.empty()) AppendMenuW(gRecentMenu, MF_STRING | MF_GRAYED, 0, L"No recent files");
    else {
        for (size_t i = 0; i < gRecent.size(); ++i) {
            wstring label = L"&" + std::to_wstring(i + 1) + L"  " + gRecent[i];
            AppendMenuW(gRecentMenu, MF_STRING, ID_RECENT_FIRST + static_cast<UINT>(i), label.c_str());
        }
        AppendMenuW(gRecentMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(gRecentMenu, MF_STRING, ID_RECENT_CLEAR, L"Clear Recent Files");
    }
}

bool DecodeDocument(const vector<uint8_t>& bytes, wstring& text, Encoding& encoding) {
    size_t offset = 0;
    if (bytes.size() >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) {
        encoding = Encoding::Utf8Bom; offset = 3;
    } else encoding = Encoding::Utf8;
    bool valid = false;
    text = Utf8ToWide(reinterpret_cast<const char*>(bytes.data() + offset),
                      static_cast<int>(bytes.size() - offset), true, &valid);
    if (!valid) {
        encoding = Encoding::Windows1252;
        text = CodePageToWide(reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()), 1252);
    }
    return true;
}

bool LoadDocumentFile(const wstring& path, Document& doc, bool showError) {
    vector<uint8_t> bytes; wstring error;
    if (!ReadWholeFile(path, bytes, error)) {
        if (showError) MessageBoxW(gMain, (L"Could not open:\n" + path + L"\n\n" + error).c_str(),
                                   kProduct, MB_ICONERROR);
        return false;
    }
    DecodeDocument(bytes, doc.text, doc.encoding);
    doc.path = FullPath(path);
    doc.name = BaseName(doc.path);
    doc.modified = false;
    doc.selStart = doc.selEnd = doc.firstLine = doc.hScroll = 0;
    return true;
}

bool IsEmptyPlaceholder() {
    if (gActive < 0) return false;
    const auto& doc = gDocuments[gActive];
    return doc.path.empty() && doc.name == L"untitled" && !doc.modified && doc.text.empty() &&
           GetWindowTextLengthW(gEdit) == 0;
}

void OpenPath(const wstring& input) {
    DWORD attr = GetFileAttributesW(input.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) return;
    wstring path = FullPath(input);
    for (size_t i = 0; i < gDocuments.size(); ++i) {
        if (!gDocuments[i].path.empty() && SamePath(gDocuments[i].path, path)) {
            SelectDocument(static_cast<int>(i)); AddRecent(path); return;
        }
    }
    Document doc;
    if (!LoadDocumentFile(path, doc, true)) return;
    SaveEditState();
    if (IsEmptyPlaceholder()) gDocuments[gActive] = std::move(doc);
    else { gDocuments.push_back(std::move(doc)); gActive = static_cast<int>(gDocuments.size()) - 1; }
    RefreshAllTabs();
    SelectDocument(gActive);
    AddRecent(path);
    Notice(L"Opened " + path);
}

void OpenFilesDialog() {
    vector<wchar_t> buffer(65536, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = gMain;
    dialog.lpstrFile = buffer.data(); dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.lpstrFilter = L"Text and source files\0*.txt;*.md;*.json;*.py;*.js;*.jsx;*.ts;*.tsx;*.sql;*.yaml;*.yml;*.html;*.htm;*.css;*.ini;*.cfg\0All files\0*.*\0";
    dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&dialog)) return;
    wchar_t* first = buffer.data();
    wchar_t* next = first + wcslen(first) + 1;
    if (!*next) OpenPath(first);
    else {
        wstring directory = first;
        while (*next) { OpenPath(directory + L"\\" + next); next += wcslen(next) + 1; }
    }
}

bool ChooseSavePath(Document& doc, wstring& path) {
    vector<wchar_t> buffer(32768, L'\0');
    wstring proposed = doc.path.empty() ? doc.name : BaseName(doc.path);
    if (proposed == L"untitled") proposed = L"untitled.txt";
    wcsncpy(buffer.data(), proposed.c_str(), buffer.size() - 1);
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = gMain; dialog.lpstrFile = buffer.data();
    dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.lpstrFilter = L"Text files\0*.txt\0All files\0*.*\0";
    dialog.lpstrDefExt = L"txt";
    dialog.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&dialog)) return false;
    path = FullPath(buffer.data()); return true;
}

bool SaveDocument(int index, bool saveAs) {
    if (index < 0 || index >= static_cast<int>(gDocuments.size())) return false;
    if (index == gActive) SaveEditState();
    Document& doc = gDocuments[index];
    wstring path = doc.path;
    if (saveAs || path.empty()) if (!ChooseSavePath(doc, path)) return false;
    wstring error;
    if (!WriteWholeFile(path, WideToBytes(doc.text, doc.encoding), error)) {
        MessageBoxW(gMain, (L"Could not save:\n" + path + L"\n\n" + error).c_str(),
                    kProduct, MB_ICONERROR); return false;
    }
    doc.path = FullPath(path); doc.name = BaseName(doc.path); doc.modified = false;
    if (index == gActive) SendMessageW(gEdit, EM_SETMODIFY, FALSE, 0);
    RefreshTab(index); UpdateTitle(); UpdateStatus(); ApplyEditorFormatting();
    AddRecent(doc.path);
    Notice(L"Saved to " + doc.path);
    return true;
}

void NewDocument() {
    SaveEditState();
    gDocuments.emplace_back();
    gActive = static_cast<int>(gDocuments.size()) - 1;
    RefreshAllTabs(); SelectDocument(gActive);
}

bool CloseDocument(int index) {
    if (index < 0 || index >= static_cast<int>(gDocuments.size())) return false;
    if (index == gActive) SaveEditState();
    if (gDocuments[index].modified) {
        wstring question = L"Save changes to " + gDocuments[index].name + L"?";
        int answer = MessageBoxW(gMain, question.c_str(), kProduct, MB_YESNOCANCEL | MB_ICONWARNING);
        if (answer == IDCANCEL) return false;
        if (answer == IDYES && !SaveDocument(index, false)) return false;
    }
    gDocuments.erase(gDocuments.begin() + index);
    if (gDocuments.empty()) gDocuments.emplace_back();
    if (gActive >= static_cast<int>(gDocuments.size())) gActive = static_cast<int>(gDocuments.size()) - 1;
    else if (index < gActive) --gActive;
    RefreshAllTabs(); SelectDocument(gActive); return true;
}

void SelectDocument(int index) {
    if (index < 0 || index >= static_cast<int>(gDocuments.size())) return;
    if (gActive >= 0 && gActive < static_cast<int>(gDocuments.size()) && gActive != index) SaveEditState();
    gActive = index; TabCtrl_SetCurSel(gTabs, index);
    Document& doc = gDocuments[index];
    gLoading = true;
    SetEditText(doc.text);
    SendMessageW(gEdit, EM_SETMODIFY, doc.modified, 0);
    CHARRANGE range{doc.selStart, doc.selEnd};
    SendMessageW(gEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&range));
    int now = static_cast<int>(SendMessageW(gEdit, EM_GETFIRSTVISIBLELINE, 0, 0));
    SendMessageW(gEdit, EM_LINESCROLL, 0, doc.firstLine - now);
    SetScrollPos(gEdit, SB_HORZ, doc.hScroll, TRUE);
    SendMessageW(gEdit, WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, doc.hScroll), 0);
    gLoading = false;
    ApplyEditorFormatting(); UpdateTitle(); UpdateStatus();
    InvalidateRect(gGutter, nullptr, TRUE);
    SetFocus(gEdit);
}

// TOM ranges format text without moving RichEdit's live selection. Restoring
// only EM_EXGETSEL's sorted endpoints loses the active end and Shift anchor.
void FormatRange(ITextDocument* document, LONG begin, LONG end, bool currentLine) {
    ITextRange* range = nullptr;
    if (FAILED(document->Range(begin, end, &range))) return;
    ITextFont* font = nullptr;
    if (SUCCEEDED(range->GetFont(&font))) {
        font->SetBackColor(currentLine ? RGB(40, 40, 40) : RGB(30, 30, 30));
        if (!currentLine) {
            font->SetForeColor(kEditorTextColor);
            font->SetBold(tomFalse);
        }
        font->Release();
    }
    range->Release();
}

ITextDocument* GetTextDocument() {
    IUnknown* richEdit = nullptr;
    ITextDocument* textDocument = nullptr;
    SendMessageW(gEdit, EM_GETOLEINTERFACE, 0, reinterpret_cast<LPARAM>(&richEdit));
    if (richEdit) {
        richEdit->QueryInterface(kTextDocumentIid, reinterpret_cast<void**>(&textDocument));
        richEdit->Release();
    }
    return textDocument;
}

void ApplyEditorFormatting() {
    if (!gEdit || gActive < 0 || gLoading || gMouseSelecting || GetCapture() == gEdit) return;
    // Formatting ranges use RichEdit offsets, so CR must not expand to CRLF.
    wstring text = GetPositionAlignedEditText();
    CHARRANGE selection{}; SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    POINT scrollPosition{};
    SendMessageW(gEdit, EM_GETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&scrollPosition));
    BOOL modified = static_cast<BOOL>(SendMessageW(gEdit, EM_GETMODIFY, 0, 0));
    LRESULT eventMask = SendMessageW(gEdit, EM_GETEVENTMASK, 0, 0);
    ITextDocument* textDocument = GetTextDocument();
    if (!textDocument) return;
    LONG undoState = 0;
    textDocument->Undo(tomSuspend, &undoState);
    gLoading = true; SendMessageW(gEdit, WM_SETREDRAW, FALSE, 0); SendMessageW(gEdit, EM_SETEVENTMASK, 0, 0);
    CHARFORMAT2W base{}; base.cbSize = sizeof(base); base.dwMask = CFM_COLOR | CFM_BACKCOLOR | CFM_BOLD;
    base.crTextColor = kEditorTextColor; base.crBackColor = RGB(30, 30, 30); base.dwEffects = 0;
    SendMessageW(gEdit, EM_SETCHARFORMAT, SCF_DEFAULT, reinterpret_cast<LPARAM>(&base));
    FormatRange(textDocument, 0, static_cast<LONG>(text.size()) + 1, false);
    LONG cursor = selection.cpMin;
    LONG line = static_cast<LONG>(SendMessageW(gEdit, EM_LINEFROMCHAR, cursor, 0));
    LONG lineStart = static_cast<LONG>(SendMessageW(gEdit, EM_LINEINDEX, line, 0));
    LONG nextStart = static_cast<LONG>(SendMessageW(gEdit, EM_LINEINDEX, line + 1, 0));
    if (lineStart >= 0)
        FormatRange(textDocument, lineStart, nextStart < 0 ? static_cast<LONG>(text.size()) : nextStart, true);
    // Every document uses the same white foreground, including newly typed text.
    // File type is status information only; it must never change text colors.
    if (selection.cpMin == selection.cpMax)
        SendMessageW(gEdit, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&base));
    SendMessageW(gEdit, EM_SETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&scrollPosition));
    SendMessageW(gEdit, EM_SETMODIFY, modified, 0); SendMessageW(gEdit, EM_SETEVENTMASK, 0, eventMask);
    SendMessageW(gEdit, WM_SETREDRAW, TRUE, 0); InvalidateRect(gEdit, nullptr, FALSE);
    textDocument->Undo(tomResume, &undoState);
    textDocument->Release();
    gLoading = false;
}

void UpdateStatus() {
    if (gActive < 0 || !gStatus) return;
    CHARRANGE range{}; SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&range));
    vector<LONG> starts = LogicalLineStarts(GetPositionAlignedEditText());
    int line = LogicalLineFromPosition(starts, range.cpMin);
    LONG start = starts[static_cast<size_t>(line)];
    wstring pos = L"Ln " + std::to_wstring(line + 1) + L", Col " + std::to_wstring(range.cpMin - start + 1);
    wstring enc = EncodingName(gDocuments[gActive].encoding);
    wstring type = FileType(gDocuments[gActive]);
    SendMessageW(gStatus, SB_SETTEXTW, 1, reinterpret_cast<LPARAM>(pos.c_str()));
    SendMessageW(gStatus, SB_SETTEXTW, 2, reinterpret_cast<LPARAM>(enc.c_str()));
    SendMessageW(gStatus, SB_SETTEXTW, 3, reinterpret_cast<LPARAM>(type.c_str()));
}

void SetWordWrap(bool enabled) {
    gWordWrap = enabled;
    if (gOptionsMenu)
        CheckMenuItem(gOptionsMenu, ID_WORD_WRAP, MF_BYCOMMAND | (enabled ? MF_CHECKED : MF_UNCHECKED));
    if (!gEdit) return;
    DWORD options = static_cast<DWORD>(SendMessageW(gEdit, EM_GETOPTIONS, 0, 0));
    if (enabled) options &= ~ECO_AUTOHSCROLL;
    else options |= ECO_AUTOHSCROLL;
    SendMessageW(gEdit, EM_SETOPTIONS, ECOOP_SET, options);
    // MSFTEDIT uses a null target width of 0 for wrap-to-window and 1 for no-wrap.
    SendMessageW(gEdit, EM_SETTARGETDEVICE, 0, enabled ? 0 : 1);
    SendMessageW(gEdit, EM_SHOWSCROLLBAR, SB_HORZ, enabled ? FALSE : TRUE);
    SetWindowPos(gEdit, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    if (enabled) {
        POINT scroll{};
        SendMessageW(gEdit, EM_GETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&scroll));
        scroll.x = 0;
        SendMessageW(gEdit, EM_SETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&scroll));
    }
    RedrawWindow(gEdit, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_UPDATENOW);
    RedrawWindow(gGutter, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
}

void FindNext(bool forward) {
    wstring needle;
    int n = GetWindowTextLengthW(gFindText); needle.resize(n + 1); GetWindowTextW(gFindText, needle.data(), n + 1); needle.resize(n);
    if (needle.empty()) { Notice(L"Enter text to find."); return; }
    wstring hay = GetEditText(), lowerHay = hay, lowerNeedle = needle;
    std::transform(lowerHay.begin(), lowerHay.end(), lowerHay.begin(), towlower);
    std::transform(lowerNeedle.begin(), lowerNeedle.end(), lowerNeedle.begin(), towlower);
    CHARRANGE sel{}; SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    size_t found = wstring::npos;
    if (forward) {
        found = lowerHay.find(lowerNeedle, static_cast<size_t>(sel.cpMax));
        if (found == wstring::npos) found = lowerHay.find(lowerNeedle);
    } else {
        size_t before = sel.cpMin > 0 ? static_cast<size_t>(sel.cpMin - 1) : wstring::npos;
        found = lowerHay.rfind(lowerNeedle, before);
        if (found == wstring::npos) found = lowerHay.rfind(lowerNeedle);
    }
    if (found == wstring::npos) { Notice(L"No matches found."); return; }
    CHARRANGE match{static_cast<LONG>(found), static_cast<LONG>(found + needle.size())};
    SendMessageW(gEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&match));
    SendMessageW(gEdit, EM_SCROLLCARET, 0, 0); UpdateStatus(); InvalidateRect(gGutter, nullptr, TRUE);
}

wstring ControlText(HWND control) {
    int n = GetWindowTextLengthW(control); wstring result(n + 1, L'\0');
    GetWindowTextW(control, result.data(), n + 1); result.resize(n); return result;
}

void ReplaceOne() {
    wstring needle = ControlText(gFindText), replacement = ControlText(gReplaceText);
    if (needle.empty()) return;
    CHARRANGE sel{}; SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    wstring selected;
    if (sel.cpMax > sel.cpMin) { wstring all = GetEditText(); selected = all.substr(sel.cpMin, sel.cpMax - sel.cpMin); }
    auto lower = [](wstring s) { std::transform(s.begin(), s.end(), s.begin(), towlower); return s; };
    if (lower(selected) == lower(needle)) SendMessageW(gEdit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(replacement.c_str()));
    FindNext(true);
}

void ReplaceAll() {
    wstring needle = ControlText(gFindText), replacement = ControlText(gReplaceText);
    if (needle.empty()) return;
    wstring text = GetEditText(), lowerText = text, lowerNeedle = needle;
    std::transform(lowerText.begin(), lowerText.end(), lowerText.begin(), towlower);
    std::transform(lowerNeedle.begin(), lowerNeedle.end(), lowerNeedle.begin(), towlower);
    size_t pos = 0; int count = 0;
    while ((pos = lowerText.find(lowerNeedle, pos)) != wstring::npos) {
        text.replace(pos, needle.size(), replacement); lowerText.replace(pos, needle.size(), Lower(replacement));
        pos += replacement.size(); ++count;
    }
    if (count) { CHARRANGE all{0, -1}; SendMessageW(gEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&all)); SendMessageW(gEdit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(text.c_str())); }
    Notice(std::to_wstring(count) + (count == 1 ? L" replacement made." : L" replacements made."));
}

void ShowFindBar(bool replace) {
    gFindReplaceMode = replace;
    ShowWindow(gReplaceText, replace ? SW_SHOW : SW_HIDE);
    for (int id : {ID_REPLACE_ONE, ID_REPLACE_ALL}) ShowWindow(GetDlgItem(gFindBar, id), replace ? SW_SHOW : SW_HIDE);
    ShowWindow(gFindBar, SW_SHOW); Layout();
    CHARRANGE range{}; SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&range));
    if (range.cpMax > range.cpMin) {
        wstring all = GetEditText(); wstring selected = all.substr(range.cpMin, range.cpMax - range.cpMin);
        SetWindowTextW(gFindText, selected.c_str());
    }
    SetFocus(gFindText); SendMessageW(gFindText, EM_SETSEL, 0, -1);
}

void HideFindBar() { ShowWindow(gFindBar, SW_HIDE); Layout(); SetFocus(gEdit); }

bool ContinueList() {
    CHARRANGE sel{}; SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    if (sel.cpMin != sel.cpMax) return false;
    LONG line = static_cast<LONG>(SendMessageW(gEdit, EM_LINEFROMCHAR, sel.cpMin, 0));
    LONG begin = static_cast<LONG>(SendMessageW(gEdit, EM_LINEINDEX, line, 0));
    if (begin < 0 || sel.cpMin < begin) return false;
    wstring before(static_cast<size_t>(sel.cpMin - begin) + 1, L'\0');
    TEXTRANGEW range{{begin, sel.cpMin}, before.data()};
    LRESULT copied = SendMessageW(gEdit, EM_GETTEXTRANGE, 0, reinterpret_cast<LPARAM>(&range));
    if (copied < 0) return false;
    before.resize(static_cast<size_t>(copied));
    size_t p = 0; while (p < before.size() && (before[p] == L' ' || before[p] == L'\t')) ++p;
    wstring marker;
    if (p + 1 < before.size() &&
        (before[p] == L'-' || before[p] == L'*' || before[p] == L'+') &&
        before[p + 1] == L' ') {
        marker = before.substr(p, 2);
    } else {
        size_t numberEnd = p;
        while (numberEnd < before.size() && before[numberEnd] >= L'0' && before[numberEnd] <= L'9') ++numberEnd;
        if (numberEnd == p || numberEnd + 1 >= before.size() ||
            before[numberEnd] != L'.' || before[numberEnd + 1] != L' ') return false;
        wstring number = before.substr(p, numberEnd - p);
        size_t digit = number.size();
        while (digit > 0 && number[digit - 1] == L'9') number[--digit] = L'0';
        if (digit == 0) number.insert(number.begin(), L'1');
        else ++number[digit - 1];
        marker = number + L". ";
    }
    // RichEdit uses a single carriage return for one paragraph break. Using
    // CRLF with EM_REPLACESEL produces two visible lines on current Windows.
    wstring prefix = L"\r" + before.substr(0, p) + marker;
    SendMessageW(gEdit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(prefix.c_str()));
    return true;
}

bool InsertIndentedLine() {
    if (!gKeepIndent) return false;
    CHARRANGE sel{};
    SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    LONG line = static_cast<LONG>(SendMessageW(gEdit, EM_LINEFROMCHAR, sel.cpMin, 0));
    LONG begin = static_cast<LONG>(SendMessageW(gEdit, EM_LINEINDEX, line, 0));
    if (begin < 0 || sel.cpMin < begin) return false;
    wstring before(static_cast<size_t>(sel.cpMin - begin) + 1, L'\0');
    TEXTRANGEW range{{begin, sel.cpMin}, before.data()};
    LRESULT copied = SendMessageW(gEdit, EM_GETTEXTRANGE, 0, reinterpret_cast<LPARAM>(&range));
    if (copied < 0) return false;
    before.resize(static_cast<size_t>(copied));
    size_t indentEnd = 0;
    while (indentEnd < before.size() && (before[indentEnd] == L' ' || before[indentEnd] == L'\t')) {
        ++indentEnd;
    }
    wstring replacement = L"\r" + before.substr(0, indentEnd);
    SendMessageW(gEdit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(replacement.c_str()));
    return true;
}

bool HandleReturn() {
    return ContinueList() || InsertIndentedLine();
}

bool IndentSelection(int spaces, bool outdent) {
    CHARRANGE selection{};
    SendMessageW(gEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    if (selection.cpMin == selection.cpMax) return false;

    const wstring text = GetPositionAlignedEditText();
    const vector<LONG> starts = LogicalLineStarts(text);
    const int first = LogicalLineFromPosition(starts, selection.cpMin);
    // A selection ending at the start of a line does not include that line.
    const int last = LogicalLineFromPosition(starts, selection.cpMax - 1);
    const LONG begin = starts[first];
    const LONG end = last + 1 < static_cast<int>(starts.size())
        ? starts[last + 1] : static_cast<LONG>(text.size());
    wstring replacement;
    LONG startChange = 0, endChange = 0;
    for (int line = first; line <= last; ++line) {
        const LONG lineStart = starts[line];
        const LONG lineEnd = line == last ? end : starts[line + 1];
        LONG removed = 0;
        if (outdent) {
            while (removed < spaces && lineStart + removed < lineEnd &&
                   text[lineStart + removed] == L' ') ++removed;
        } else {
            replacement.append(spaces, L' ');
        }
        replacement.append(text, lineStart + removed, lineEnd - lineStart - removed);
        if (line == first) {
            startChange = outdent ? -std::min(removed, selection.cpMin - begin)
                                  : (selection.cpMin == begin ? 0 : spaces);
        }
        endChange += outdent ? -std::min(removed, selection.cpMax - lineStart) : spaces;
    }
    if (text.compare(begin, end - begin, replacement) == 0) return true;

    // Keep the same active end when the user selected from bottom to top.
    ITextSelection* textSelection = nullptr;
    ITextDocument* document = GetTextDocument();
    if (document) {
        document->GetSelection(&textSelection);
        document->Release();
    }
    LONG flags = 0;
    if (textSelection) textSelection->GetFlags(&flags);

    // One replacement makes the entire block a single undoable edit. Use
    // raw paragraph marks throughout so wrapped rows and CRLF offsets agree.
    POINT scroll{};
    SendMessageW(gEdit, EM_GETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&scroll));
    SendMessageW(gEdit, EM_STOPGROUPTYPING, 0, 0);
    CHARRANGE block{begin, end};
    SendMessageW(gEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&block));
    SendMessageW(gEdit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(replacement.c_str()));
    SendMessageW(gEdit, EM_STOPGROUPTYPING, 0, 0);
    selection.cpMin += startChange;
    selection.cpMax += endChange;
    SendMessageW(gEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    if (textSelection) {
        const bool startActive = (flags & tomSelStartActive) != 0;
        LONG currentFlags = 0;
        if (SUCCEEDED(textSelection->GetFlags(&currentFlags)))
            textSelection->SetFlags((currentFlags & ~tomSelStartActive) |
                                    (startActive ? tomSelStartActive : 0));
        textSelection->Release();
    }
    SendMessageW(gEdit, EM_SETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&scroll));
    UpdateStatus();
    InvalidateRect(gGutter, nullptr, FALSE);
    return true;
}

LRESULT CALLBACK EditSubclass(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                              UINT_PTR, DWORD_PTR) {
    if (msg == WM_CONTEXTMENU) {
        ShowEditorContextMenu(hwnd, lParam);
        return 0;
    }
    if (msg == WM_RBUTTONDOWN) {
        CHARRANGE selection{};
        SendMessageW(hwnd, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
        POINTL point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        LONG character = static_cast<LONG>(SendMessageW(hwnd, EM_CHARFROMPOS, 0,
                                                        reinterpret_cast<LPARAM>(&point)));
        gPreserveRightClickSelection = selection.cpMin <= character &&
                                       character < selection.cpMax;
        if (gPreserveRightClickSelection) return 0;
    }
    if (msg == WM_RBUTTONUP && gPreserveRightClickSelection) {
        gPreserveRightClickSelection = false;
        POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ClientToScreen(hwnd, &point);
        ShowEditorContextMenu(hwnd, MAKELPARAM(point.x, point.y));
        return 0;
    }
    const bool keyboardClipboard = msg == WM_KEYDOWN &&
        (GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000) &&
        (wParam == 'C' || wParam == 'X' || wParam == 'V');
    const bool directClipboard = msg == WM_COPY || msg == WM_CUT || msg == WM_PASTE;
    const bool observeClipboard = keyboardClipboard || directClipboard;
    const bool outerClipboard = observeClipboard && gClipboardOperationDepth == 0;
    const bool selectedBefore = outerClipboard && HasSelection();
    const bool pasteAvailable = outerClipboard && CanPasteText();
    const unsigned long changesBefore = gEditChangeSerial;
    const DWORD clipboardBefore = outerClipboard ? GetClipboardSequenceNumber() : 0;
    if (observeClipboard) ++gClipboardOperationDepth;
    if (msg == WM_LBUTTONDOWN) {
        // Let RichEdit maintain the anchor and active end for clicks,
        // Shift+clicks, and drags in either direction.
        gMouseSelecting = true;
        KillTimer(gMain, kFormatTimer);
    }
    if (msg == WM_KEYDOWN) gSuppressedIndentChar = 0;
    if ((msg == WM_KEYDOWN || msg == WM_CHAR) && (wParam == VK_TAB || wParam == VK_SPACE)) {
        // TranslateMessage produces a character after key-down. Apply the
        // indent once, including when an input path sends only WM_CHAR.
        if (msg == WM_CHAR && gSuppressedIndentChar == wParam) {
            gSuppressedIndentChar = 0;
            return 0;
        }
        if (!(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000) &&
            IndentSelection(wParam == VK_TAB ? gIndentSpaces : 1,
                            (GetKeyState(VK_SHIFT) & 0x8000) != 0)) {
            if (msg == WM_KEYDOWN) gSuppressedIndentChar = wParam;
            return 0;
        }
    }
    if (msg == WM_KEYUP && wParam == gSuppressedIndentChar) gSuppressedIndentChar = 0;
    if (msg == WM_KEYDOWN) {
        if (wParam == VK_ESCAPE && IsWindowVisible(gFindBar)) { HideFindBar(); return 0; }
        if (wParam == VK_RETURN && !(GetKeyState(VK_SHIFT) & 0x8000) && HandleReturn()) {
            gSuppressReturnChar = true;
            return 0;
        }
    }
    if (msg == WM_CHAR && wParam == L'\r' && gSuppressReturnChar) {
        gSuppressReturnChar = false;
        return 0;
    }
    if (msg == WM_CHAR && wParam == L'\r' && !(GetKeyState(VK_SHIFT) & 0x8000)) {
        // Fallback for input paths that send a character without key-down.
        if (HandleReturn()) return 0;
    }
    if (msg == WM_CHAR) gSuppressReturnChar = false;
    if (msg == WM_MOUSEWHEEL) {
        UINT systemLines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &systemLines, 0);
        int lines = systemLines == WHEEL_PAGESCROLL ? 12 : std::max(5, static_cast<int>(systemLines) * 2);
        gWheelRemainder += GET_WHEEL_DELTA_WPARAM(wParam) * lines;
        int lineSteps = gWheelRemainder / WHEEL_DELTA;
        gWheelRemainder %= WHEEL_DELTA;
        if (lineSteps != 0) {
            SendMessageW(hwnd, EM_LINESCROLL, 0, -lineSteps);
            InvalidateRect(gGutter, nullptr, FALSE);
        }
        return 0;
    }
    LRESULT result = DefSubclassProc(hwnd, msg, wParam, lParam);
    if (observeClipboard) {
        --gClipboardOperationDepth;
        if (outerClipboard) {
            const bool copied = keyboardClipboard ? wParam == 'C' : msg == WM_COPY;
            const bool cut = keyboardClipboard ? wParam == 'X' : msg == WM_CUT;
            const bool pasted = keyboardClipboard ? wParam == 'V' : msg == WM_PASTE;
            if (copied && selectedBefore && GetClipboardSequenceNumber() != clipboardBefore)
                Notice(L"Text copied");
            else if (cut && selectedBefore && gEditChangeSerial != changesBefore &&
                     GetClipboardSequenceNumber() != clipboardBefore)
                Notice(L"Text cut");
            else if (pasted && pasteAvailable && gEditChangeSerial != changesBefore)
                Notice(L"Text pasted");
        }
    }
    if (msg == WM_LBUTTONUP || msg == WM_CAPTURECHANGED) {
        gMouseSelecting = false;
    }
    if (msg == WM_VSCROLL || msg == WM_HSCROLL) {
        InvalidateRect(gGutter, nullptr, FALSE);
    }
    if (msg == WM_KEYUP || msg == WM_LBUTTONUP) {
        InvalidateRect(gGutter, nullptr, FALSE); UpdateStatus();
        if (msg == WM_KEYUP || msg == WM_LBUTTONUP) { KillTimer(gMain, kFormatTimer); SetTimer(gMain, kFormatTimer, 80, nullptr); }
    }
    return result;
}

LRESULT CALLBACK FindEditSubclass(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wParam == VK_ESCAPE) { HideFindBar(); return 0; }
    if (msg == WM_KEYDOWN && wParam == VK_RETURN) { FindNext((GetKeyState(VK_SHIFT) & 0x8000) == 0); return 0; }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK FindBarSubclass(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                UINT_PTR, DWORD_PTR) {
    if (msg == WM_COMMAND) {
        SendMessageW(gMain, WM_COMMAND, wParam, lParam);
        return 0;
    }
    if (msg == WM_CTLCOLORSTATIC) {
        SetBkColor(reinterpret_cast<HDC>(wParam), RGB(225, 225, 225));
        return reinterpret_cast<LRESULT>(gFindBrush);
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK FindButtonSubclass(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                   UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wParam == VK_ESCAPE) { HideFindBar(); return 0; }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK GutterProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{}; HDC dc = BeginPaint(hwnd, &ps); RECT rc{}; GetClientRect(hwnd, &rc);
        HBRUSH background = CreateSolidBrush(RGB(37, 37, 38));
        FillRect(dc, &rc, background); DeleteObject(background);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(120, 120, 120)); SelectObject(dc, gEditorFont);
        int first = static_cast<int>(SendMessageW(gEdit, EM_GETFIRSTVISIBLELINE, 0, 0));
        int count = static_cast<int>(SendMessageW(gEdit, EM_GETLINECOUNT, 0, 0));
        LONG currentPos = 0; SendMessageW(gEdit, EM_GETSEL, reinterpret_cast<WPARAM>(&currentPos), 0);
        vector<LONG> logicalStarts = LogicalLineStarts(GetPositionAlignedEditText());
        int current = LogicalLineFromPosition(logicalStarts, currentPos);
        for (int line = first; line < count; ++line) {
            LONG index = static_cast<LONG>(SendMessageW(gEdit, EM_LINEINDEX, line, 0));
            if (index < 0) continue;
            POINTL pt{}; SendMessageW(gEdit, EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&pt), index);
            if (pt.y > rc.bottom) break;
            auto logical = std::lower_bound(logicalStarts.begin(), logicalStarts.end(), index);
            if (logical == logicalStarts.end() || *logical != index) continue;
            int logicalLine = static_cast<int>(logical - logicalStarts.begin());
            wstring number = std::to_wstring(logicalLine + 1);
            RECT nr{0, static_cast<LONG>(pt.y), rc.right - 8, static_cast<LONG>(pt.y + 24)};
            if (logicalLine == current) SetTextColor(dc, RGB(230, 230, 230));
            DrawTextW(dc, number.c_str(), -1, &nr, DT_RIGHT | DT_TOP | DT_SINGLELINE);
            if (logicalLine == current) SetTextColor(dc, RGB(120, 120, 120));
        }
        EndPaint(hwnd, &ps); return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK StatusProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == SB_SETTEXTW) {
        int part = static_cast<int>(wParam & 0xff);
        if (part >= 0 && part < 4) {
            const wchar_t* value = reinterpret_cast<const wchar_t*>(lParam);
            gStatusText[part] = value ? value : L"";
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return TRUE;
    }
    if (msg == SB_SETPARTS) {
        int count = std::min<int>(static_cast<int>(wParam), 4);
        const int* parts = reinterpret_cast<const int*>(lParam);
        for (int i = 0; i < count; ++i) gStatusParts[i] = parts[i];
        InvalidateRect(hwnd, nullptr, FALSE);
        return TRUE;
    }
    if (msg == SB_SETBKCOLOR) return RGB(199,204,211);
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT paint{}; HDC dc = BeginPaint(hwnd, &paint);
        RECT client{}; GetClientRect(hwnd, &client);
        HBRUSH background = CreateSolidBrush(RGB(199,204,211));
        FillRect(dc, &client, background); DeleteObject(background);
        int iconTop = std::max(3L, (client.bottom - 9) / 2);
        HBRUSH iconFill = CreateSolidBrush(RGB(169,176,184));
        HPEN iconPen = CreatePen(PS_SOLID, 1, RGB(91,99,108));
        HGDIOBJ oldBrush = SelectObject(dc, iconFill), oldPen = SelectObject(dc, iconPen);
        RoundRect(dc, 7, iconTop, 21, iconTop + 9, 3, 3);
        MoveToEx(dc, 9, iconTop + 7, nullptr); LineTo(dc, 19, iconTop + 7);
        SelectObject(dc, oldPen); SelectObject(dc, oldBrush);
        DeleteObject(iconPen); DeleteObject(iconFill);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(76,83,92));
        SelectObject(dc, gStatusFont);
        int left = 28;
        for (int part = 0; part < 4; ++part) {
            int right = gStatusParts[part] < 0 ? client.right : gStatusParts[part];
            RECT textRect{left, 0, std::max(left, right - 4), client.bottom};
            DrawTextW(dc, gStatusText[part].c_str(), -1, &textRect,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            left = right + 5;
        }
        EndPaint(hwnd, &paint); return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK RenameProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto finish = [&](bool accept) {
        int index = static_cast<int>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (accept && index >= 0 && index < static_cast<int>(gDocuments.size())) {
            wstring name = BaseName(Trim(ControlText(hwnd)));
            if (!name.empty()) {
                gDocuments[index].name = name;
                RefreshTab(index);
                if (index == gActive) { UpdateTitle(); UpdateStatus(); ApplyEditorFormatting(); }
            }
        }
        gRename = nullptr;
        DestroyWindow(hwnd);
        SetFocus(gEdit);
    };
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { finish(true); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { finish(false); return 0; }
    if (msg == WM_KILLFOCUS) { finish(true); return 0; }
    return CallWindowProcW(gRenameOriginal, hwnd, msg, wp, lp);
}

void BeginRename(int index) {
    if (index < 0 || index >= static_cast<int>(gDocuments.size())) return;
    if (!gDocuments[index].path.empty()) { Notice(L"Saved tabs use their real filename and cannot be renamed here."); return; }
    RECT rc{}; TabCtrl_GetItemRect(gTabs, index, &rc); rc.left += 8; rc.right -= 29; rc.top += 3; rc.bottom -= 3;
    if (gRename) DestroyWindow(gRename);
    gRename = CreateWindowExW(0, L"EDIT", gDocuments[index].name.c_str(), WS_CHILD | WS_VISIBLE | WS_BORDER | ES_CENTER | ES_AUTOHSCROLL,
                              rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, gTabs, nullptr, gInstance, nullptr);
    SendMessageW(gRename, WM_SETFONT, reinterpret_cast<WPARAM>(gUiFont), TRUE);
    SetWindowLongPtrW(gRename, GWLP_USERDATA, index);
    gRenameOriginal = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
        gRename, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(RenameProc)));
    SetFocus(gRename); SendMessageW(gRename, EM_SETSEL, 0, -1);
}

int HitTab(POINT point) {
    TCHITTESTINFO hit{}; hit.pt = point; return TabCtrl_HitTest(gTabs, &hit);
}

bool HitClose(int index, POINT point) {
    RECT rc{}; if (!TabCtrl_GetItemRect(gTabs, index, &rc)) return false;
    RECT close{rc.right - 27, rc.top + 4, rc.right - 5, rc.bottom - 4};
    return PtInRect(&close, point);
}

int DraggedTabLeft(HWND hwnd, int source, int pointerX) {
    RECT client{}, sourceRect{};
    GetClientRect(hwnd, &client);
    if (!TabCtrl_GetItemRect(hwnd, source, &sourceRect)) return 0;
    const int width = sourceRect.right - sourceRect.left;
    const int maximumLeft = std::max(0L, client.right - width);
    return std::clamp(pointerX - gDragOffsetX, 0, maximumLeft);
}

int TabDropIndex(HWND hwnd, int source, int draggedLeft) {
    const int count = TabCtrl_GetItemCount(hwnd);
    if (source < 0 || source >= count || count <= 1) return std::max(0, source);
    RECT sourceRect{};
    if (!TabCtrl_GetItemRect(hwnd, source, &sourceRect)) return source;
    const int draggedRight = draggedLeft + sourceRect.right - sourceRect.left;
    int destination = source;
    if (draggedLeft < sourceRect.left) {
        for (int index = source - 1; index >= 0; --index) {
            RECT rc{};
            if (!TabCtrl_GetItemRect(hwnd, index, &rc) ||
                draggedLeft > (rc.left + rc.right) / 2) break;
            destination = index;
        }
    } else if (draggedRight > sourceRect.right) {
        for (int index = source + 1; index < count; ++index) {
            RECT rc{};
            if (!TabCtrl_GetItemRect(hwnd, index, &rc) ||
                draggedRight < (rc.left + rc.right) / 2) break;
            destination = index;
        }
    }
    return destination;
}

// The tab control creates a horizontal up-down child only when tabs overflow.
// Keep that child for its scrolling logic, but paint its two buttons ourselves.
void DrawNavButton(HDC dc, RECT rect, int icon, bool hovered, bool pressed, bool enabled) {
    Gdiplus::Graphics graphics(dc);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    const float left = static_cast<float>(rect.left + 1);
    const float top = static_cast<float>(rect.top + 1);
    const float width = static_cast<float>(std::max(1L, rect.right - rect.left - 2));
    const float height = static_cast<float>(std::max(1L, rect.bottom - rect.top - 2));
    if (enabled && (hovered || pressed)) {
        Gdiplus::GraphicsPath path;
        const float radius = std::min(5.0f, height / 4.0f);
        const float diameter = radius * 2.0f;
        path.AddArc(left, top, diameter, diameter, 180, 90);
        path.AddArc(left + width - diameter, top, diameter, diameter, 270, 90);
        path.AddArc(left + width - diameter, top + height - diameter, diameter, diameter, 0, 90);
        path.AddArc(left, top + height - diameter, diameter, diameter, 90, 90);
        path.CloseFigure();
        Gdiplus::SolidBrush fill(pressed ? Gdiplus::Color(255, 184, 184, 188)
                                          : Gdiplus::Color(255, 202, 202, 205));
        graphics.FillPath(&fill, &path);
    }
    const float cx = (rect.left + rect.right) / 2.0f;
    const float cy = (rect.top + rect.bottom) / 2.0f;
    const float reach = std::min(width, height) * 0.23f;
    Gdiplus::Pen pen(enabled ? Gdiplus::Color(255, 72, 72, 76)
                             : Gdiplus::Color(255, 154, 154, 158), 1.6f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    if (icon == 0) {
        graphics.DrawLine(&pen, cx + reach * 0.4f, cy - reach, cx - reach * 0.5f, cy);
        graphics.DrawLine(&pen, cx - reach * 0.5f, cy, cx + reach * 0.4f, cy + reach);
    } else if (icon == 1) {
        graphics.DrawLine(&pen, cx - reach * 0.4f, cy - reach, cx + reach * 0.5f, cy);
        graphics.DrawLine(&pen, cx + reach * 0.5f, cy, cx - reach * 0.4f, cy + reach);
    } else {
        graphics.DrawLine(&pen, cx - reach, cy, cx + reach, cy);
        graphics.DrawLine(&pen, cx, cy - reach, cx, cy + reach);
    }
}

int ScrollButtonAt(HWND hwnd, POINT point) {
    RECT rect{}; GetClientRect(hwnd, &rect);
    if (!PtInRect(&rect, point)) return -1;
    return point.x < (rect.left + rect.right) / 2 ? 0 : 1;
}

bool ScrollButtonEnabled(HWND hwnd, int button) {
    const int count = TabCtrl_GetItemCount(gTabs);
    if (count <= 0 || !IsWindowVisible(hwnd)) return false;
    RECT first{}, last{}, viewport{};
    if (!TabCtrl_GetItemRect(gTabs, 0, &first) ||
        !TabCtrl_GetItemRect(gTabs, count - 1, &last)) return false;
    GetWindowRect(hwnd, &viewport);
    MapWindowPoints(nullptr, gTabs, reinterpret_cast<POINT*>(&viewport), 2);
    return button == 0 ? first.left < 0 : last.right > viewport.left;
}

void PaintTabScroller(HWND hwnd, HDC dc) {
    RECT rect{}; GetClientRect(hwnd, &rect);
    if (rect.right <= 0 || rect.bottom <= 0) return;
    HDC buffer = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, rect.right, rect.bottom);
    HGDIOBJ oldBitmap = SelectObject(buffer, bitmap);
    HBRUSH background = CreateSolidBrush(RGB(218, 218, 220));
    FillRect(buffer, &rect, background);
    DeleteObject(background);
    const int middle = (rect.left + rect.right) / 2;
    RECT left{rect.left, rect.top, middle, rect.bottom};
    RECT right{middle, rect.top, rect.right, rect.bottom};
    DrawNavButton(buffer, left, 0, gScrollHover == 0, gScrollPressed == 0,
                  ScrollButtonEnabled(hwnd, 0));
    DrawNavButton(buffer, right, 1, gScrollHover == 1, gScrollPressed == 1,
                  ScrollButtonEnabled(hwnd, 1));
    BitBlt(dc, 0, 0, rect.right, rect.bottom, buffer, 0, 0, SRCCOPY);
    SelectObject(buffer, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(buffer);
}

LRESULT CALLBACK TabScrollSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                   UINT_PTR, DWORD_PTR) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(hwnd, &paint);
        PaintTabScroller(hwnd, dc);
        EndPaint(hwnd, &paint);
        return 0;
    }
    if (msg == WM_PRINTCLIENT) {
        PaintTabScroller(hwnd, reinterpret_cast<HDC>(wp));
        return 0;
    }
    if (msg == WM_MOUSEMOVE) {
        POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int hover = ScrollButtonAt(hwnd, point);
        if (hover != gScrollHover) {
            gScrollHover = hover;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tracking);
        if (gScrollPressed >= 0) {
            LRESULT result = DefSubclassProc(hwnd, msg, wp, lp);
            InvalidateRect(hwnd, nullptr, FALSE);
            return result;
        }
        return 0;
    }
    if (msg == WM_MOUSELEAVE) {
        gScrollHover = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    if (msg == WM_LBUTTONDOWN) {
        POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int button = ScrollButtonAt(hwnd, point);
        if (button < 0 || !ScrollButtonEnabled(hwnd, button)) return 0;
        gScrollPressed = button;
    }
    if (msg == WM_LBUTTONUP || msg == WM_CAPTURECHANGED) gScrollPressed = -1;
    LRESULT result = DefSubclassProc(hwnd, msg, wp, lp);
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || msg == WM_CAPTURECHANGED)
        RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE);
    return result;
}

void UpdateTabTooltips() {
    if (!gTabTooltips) return;
    TOOLINFOW plus{}; plus.cbSize = sizeof(plus);
    plus.hwnd = gMain; plus.uId = 3; plus.rect = gNewTabRect;
    SendMessageW(gTabTooltips, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&plus));
    if (!gTabScroller) return;
    RECT rect{}; GetClientRect(gTabScroller, &rect);
    for (UINT id = 1; id <= 2; ++id) {
        TOOLINFOW tool{}; tool.cbSize = sizeof(tool);
        tool.hwnd = gTabScroller; tool.uId = id;
        tool.rect = id == 1 ? RECT{0, 0, rect.right / 2, rect.bottom}
                            : RECT{rect.right / 2, 0, rect.right, rect.bottom};
        SendMessageW(gTabTooltips, TTM_NEWTOOLRECTW, 0,
                     reinterpret_cast<LPARAM>(&tool));
    }
}

void EnsureTabScroller() {
    HWND scroller = FindWindowExW(gTabs, nullptr, UPDOWN_CLASSW, nullptr);
    if (scroller == gTabScroller) return;
    if (gTabScroller && gTabTooltips) {
        for (UINT id = 1; id <= 2; ++id) {
            TOOLINFOW oldTool{}; oldTool.cbSize = sizeof(oldTool);
            oldTool.hwnd = gTabScroller; oldTool.uId = id;
            SendMessageW(gTabTooltips, TTM_DELTOOLW, 0,
                         reinterpret_cast<LPARAM>(&oldTool));
        }
    }
    gTabScroller = scroller;
    gScrollHover = gScrollPressed = -1;
    if (!scroller) return;
    SetWindowSubclass(scroller, TabScrollSubclass, 1, 0);
    LONG_PTR style = GetWindowLongPtrW(scroller, GWL_STYLE);
    LONG_PTR extended = GetWindowLongPtrW(scroller, GWL_EXSTYLE);
    if (style & WS_BORDER) SetWindowLongPtrW(scroller, GWL_STYLE, style & ~WS_BORDER);
    if (extended & (WS_EX_CLIENTEDGE | WS_EX_STATICEDGE))
        SetWindowLongPtrW(scroller, GWL_EXSTYLE,
                          extended & ~(WS_EX_CLIENTEDGE | WS_EX_STATICEDGE));
    if ((style & WS_BORDER) || (extended & (WS_EX_CLIENTEDGE | WS_EX_STATICEDGE)))
        SetWindowPos(scroller, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    if (gTabTooltips) {
        for (UINT id = 1; id <= 2; ++id) {
            TOOLINFOW tool{}; tool.cbSize = sizeof(tool);
            tool.uFlags = TTF_SUBCLASS;
            tool.hwnd = scroller; tool.uId = id;
            tool.lpszText = const_cast<LPWSTR>(id == 1 ? L"Scroll tabs left"
                                                    : L"Scroll tabs right");
            SendMessageW(gTabTooltips, TTM_ADDTOOLW, 0,
                         reinterpret_cast<LPARAM>(&tool));
        }
        UpdateTabTooltips();
    }
}

void CreateTabTooltips() {
    gTabTooltips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
        WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT,
        CW_USEDEFAULT, CW_USEDEFAULT, gMain, nullptr, gInstance, nullptr);
    if (!gTabTooltips) return;
    SetWindowPos(gTabTooltips, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    TOOLINFOW plus{}; plus.cbSize = sizeof(plus);
    plus.uFlags = TTF_SUBCLASS;
    plus.hwnd = gMain; plus.uId = 3;
    plus.lpszText = const_cast<LPWSTR>(L"New tab");
    SendMessageW(gTabTooltips, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&plus));
    EnsureTabScroller();
    UpdateTabTooltips();
}

LRESULT CALLBACK TabSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_SIZE || (msg == WM_PARENTNOTIFY && LOWORD(wp) == WM_CREATE)) {
        LRESULT result = CallWindowProcW(gTabOriginal, hwnd, msg, wp, lp);
        EnsureTabScroller();
        UpdateTabTooltips();
        return result;
    }
    if (msg == WM_PAINT) {
        PAINTSTRUCT paint{}; HDC dc = BeginPaint(hwnd, &paint);
        RECT client{}; GetClientRect(hwnd, &client);
        HDC buffer = CreateCompatibleDC(dc);
        HBITMAP bitmap = CreateCompatibleBitmap(dc, std::max(1L, client.right), std::max(1L, client.bottom));
        HGDIOBJ oldBitmap = SelectObject(buffer, bitmap);
        HBRUSH strip = CreateSolidBrush(RGB(218,218,220));
        FillRect(buffer, &client, strip); DeleteObject(strip);
        int count = TabCtrl_GetItemCount(hwnd);
        auto paintItem = [&](int index) {
            RECT itemRect{};
            if (!TabCtrl_GetItemRect(hwnd, index, &itemRect) ||
                itemRect.right <= client.left || itemRect.left >= client.right) return;
            DRAWITEMSTRUCT item{};
            item.CtlType = ODT_TAB; item.itemID = static_cast<UINT>(index);
            item.itemAction = ODA_DRAWENTIRE;
            item.itemState = index == gActive ? ODS_SELECTED : 0;
            item.hwndItem = hwnd; item.hDC = buffer; item.rcItem = itemRect;
            DrawTab(&item);
        };
        if (gTabDragging && gDragTab >= 0 && gDragTab < count &&
            gDropTab >= 0 && gDropTab < count) {
            vector<int> previewOrder;
            previewOrder.reserve(count);
            for (int index = 0; index < count; ++index)
                if (index != gDragTab) previewOrder.push_back(index);
            previewOrder.insert(previewOrder.begin() + gDropTab, gDragTab);

            for (int slot = 0; slot < count; ++slot) {
                int documentIndex = previewOrder[slot];
                if (documentIndex == gDragTab) continue;
                RECT slotRect{};
                if (!TabCtrl_GetItemRect(hwnd, slot, &slotRect) ||
                    slotRect.right <= client.left || slotRect.left >= client.right) continue;
                DRAWITEMSTRUCT item{};
                item.CtlType = ODT_TAB; item.itemID = static_cast<UINT>(documentIndex);
                item.itemAction = ODA_DRAWENTIRE;
                item.itemState = documentIndex == gActive ? ODS_SELECTED : 0;
                item.hwndItem = hwnd; item.hDC = buffer; item.rcItem = slotRect;
                DrawTab(&item);
            }

            RECT sourceRect{};
            if (TabCtrl_GetItemRect(hwnd, gDragTab, &sourceRect)) {
                const int width = sourceRect.right - sourceRect.left;
                const int ghostLeft = DraggedTabLeft(hwnd, gDragTab, static_cast<int>(gDragPoint.x));
                RECT ghostRect{ghostLeft, sourceRect.top, ghostLeft + width, sourceRect.bottom};

                Gdiplus::Graphics graphics(buffer);
                graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                Gdiplus::SolidBrush shadow(Gdiplus::Color(42, 0, 0, 0));
                graphics.FillRectangle(&shadow, static_cast<Gdiplus::REAL>(ghostRect.left + 2),
                                        static_cast<Gdiplus::REAL>(ghostRect.top + 2),
                                        static_cast<Gdiplus::REAL>(width),
                                        static_cast<Gdiplus::REAL>(ghostRect.bottom - ghostRect.top));

                DRAWITEMSTRUCT ghost{};
                ghost.CtlType = ODT_TAB; ghost.itemID = static_cast<UINT>(gDragTab);
                ghost.itemAction = ODA_DRAWENTIRE; ghost.itemState = ODS_SELECTED;
                ghost.hwndItem = hwnd; ghost.hDC = buffer; ghost.rcItem = ghostRect;
                DrawTab(&ghost);
            }

            RECT markerSlot{};
            if (TabCtrl_GetItemRect(hwnd, gDropTab, &markerSlot)) {
                const int markerX = std::clamp<int>(markerSlot.left + 1, 2, std::max(2L, client.right - 2));
                Gdiplus::Graphics graphics(buffer);
                graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                Gdiplus::Pen marker(Gdiplus::Color(255, 52, 132, 228), 2.0f);
                marker.SetStartCap(Gdiplus::LineCapRound);
                marker.SetEndCap(Gdiplus::LineCapRound);
                graphics.DrawLine(&marker, markerX, 3, markerX, std::max(3L, client.bottom - 3));
            }
        } else {
            for (int index = 0; index < count; ++index) if (index != gActive) paintItem(index);
            if (gActive >= 0 && gActive < count) paintItem(gActive);
        }
        BitBlt(dc, paint.rcPaint.left, paint.rcPaint.top,
               paint.rcPaint.right - paint.rcPaint.left,
               paint.rcPaint.bottom - paint.rcPaint.top,
               buffer, paint.rcPaint.left, paint.rcPaint.top, SRCCOPY);
        SelectObject(buffer, oldBitmap); DeleteObject(bitmap); DeleteDC(buffer);
        EndPaint(hwnd, &paint); return 0;
    }
    if (msg == WM_LBUTTONDOWN) {
        int hit = HitTab(pt);
        if (hit < 0) return CallWindowProcW(gTabOriginal, hwnd, msg, wp, lp);
        if (HitClose(hit, pt)) { CloseDocument(hit); return 0; }
        RECT tabRect{}; TabCtrl_GetItemRect(hwnd, hit, &tabRect);
        gDragTab = hit; gDropTab = hit; gDragStart = pt; gDragPoint = pt;
        gDragOffsetX = pt.x - tabRect.left; gTabDragging = false; SetCapture(hwnd);
        SelectDocument(hit); return 0;
    }
    if (msg == WM_LBUTTONDBLCLK) { int hit = HitTab(pt); if (hit >= 0) BeginRename(hit); return 0; }
    if (msg == WM_MOUSEMOVE && gDragTab >= 0 && (wp & MK_LBUTTON)) {
        if (!gTabDragging &&
            (abs(pt.x - gDragStart.x) >= GetSystemMetrics(SM_CXDRAG) ||
             abs(pt.y - gDragStart.y) >= GetSystemMetrics(SM_CYDRAG))) {
            gTabDragging = true;
            gHoverTab = -1;
        }
        if (gTabDragging) {
            gDragPoint = pt;
            const int draggedLeft = DraggedTabLeft(hwnd, gDragTab, static_cast<int>(pt.x));
            gDropTab = TabDropIndex(hwnd, gDragTab, draggedLeft);
            RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE);
        }
        return 0;
    }
    if (msg == WM_MOUSEMOVE) {
        int hover = HitTab(pt);
        if (hover != gHoverTab) { gHoverTab = hover; InvalidateRect(hwnd, nullptr, FALSE); }
        TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tracking);
    }
    if (msg == WM_MOUSELEAVE) { gHoverTab = -1; InvalidateRect(hwnd, nullptr, FALSE); return 0; }
    if (msg == WM_LBUTTONUP && gDragTab >= 0) {
        const int source = gDragTab;
        const int destination = gTabDragging ? gDropTab : source;
        const bool reorder = gTabDragging && destination >= 0 &&
                             destination < static_cast<int>(gDocuments.size()) && destination != source;
        gDragTab = -1; gDropTab = -1; gTabDragging = false;
        if (GetCapture() == hwnd) ReleaseCapture();
        if (reorder) {
            SaveEditState();
            Document moving = std::move(gDocuments[source]);
            gDocuments.erase(gDocuments.begin() + source);
            gDocuments.insert(gDocuments.begin() + destination, std::move(moving));
            gActive = destination;
            RefreshAllTabs();
            SelectDocument(destination);
        } else {
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    if (msg == WM_CAPTURECHANGED && gDragTab >= 0) {
        gDragTab = -1; gDropTab = -1; gTabDragging = false;
        InvalidateRect(hwnd, nullptr, FALSE);
    }
    return CallWindowProcW(gTabOriginal, hwnd, msg, wp, lp);
}

void DrawTab(const DRAWITEMSTRUCT* item) {
    int index = static_cast<int>(item->itemID);
    if (index < 0 || index >= static_cast<int>(gDocuments.size())) return;
    HDC dc = item->hDC; RECT rc = item->rcItem;
    bool selected = index == gActive;
    bool hovered = index == gHoverTab;
    COLORREF tabColor = selected ? RGB(55, 55, 58) : hovered ? RGB(208, 208, 211) : RGB(198, 198, 201);
    Gdiplus::Graphics graphics(dc);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    const Gdiplus::REAL left = static_cast<Gdiplus::REAL>(rc.left + 2);
    const Gdiplus::REAL top = static_cast<Gdiplus::REAL>(rc.top + 1);
    const Gdiplus::REAL right = static_cast<Gdiplus::REAL>(rc.right - 2);
    const Gdiplus::REAL bottom = static_cast<Gdiplus::REAL>(rc.bottom + 1);
    const Gdiplus::REAL radius = 5.0f, diameter = radius * 2.0f;
    Gdiplus::GraphicsPath shape;
    shape.StartFigure();
    shape.AddLine(left, bottom, left, top + radius);
    shape.AddArc(left, top, diameter, diameter, 180.0f, 90.0f);
    shape.AddLine(left + radius, top, right - radius, top);
    shape.AddArc(right - diameter, top, diameter, diameter, 270.0f, 90.0f);
    shape.AddLine(right, top + radius, right, bottom);
    shape.AddLine(right, bottom, left, bottom);
    shape.CloseFigure();
    Gdiplus::SolidBrush background(Gdiplus::Color(
        255, GetRValue(tabColor), GetGValue(tabColor), GetBValue(tabColor)));
    graphics.FillPath(&background, &shape);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, selected ? RGB(245,245,245) : RGB(82,82,86)); SelectObject(dc, gUiFont);
    RECT textRc{rc.left + 8, rc.top + 1, rc.right - 29, rc.bottom};
    wstring label = TabLabel(gDocuments[index]); DrawTextW(dc, label.c_str(), -1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    RECT close{rc.right - 27, rc.top, rc.right - 5, rc.bottom}; SetTextColor(dc, selected ? RGB(190,190,190) : RGB(105,105,109));
    DrawTextW(dc, L"×", 1, &close, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void DrawNewTabGlyph(HDC dc) {
    if (IsRectEmpty(&gNewTabRect)) return;
    const int width = gNewTabRect.right - gNewTabRect.left;
    const int height = gNewTabRect.bottom - gNewTabRect.top;
    HDC buffer = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
    HGDIOBJ oldBitmap = SelectObject(buffer, bitmap);
    RECT local{0, 0, width, height};
    HBRUSH background = CreateSolidBrush(RGB(218, 218, 220));
    FillRect(buffer, &local, background);
    DeleteObject(background);
    DrawNavButton(buffer, local, 2, gNewTabHover, gNewTabPressed, true);
    BitBlt(dc, gNewTabRect.left, gNewTabRect.top, width, height,
           buffer, 0, 0, SRCCOPY);
    SelectObject(buffer, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(buffer);
}

void ShowGoToLine() {
    vector<LONG> logicalStarts = LogicalLineStarts(GetPositionAlignedEditText());
    int lines = static_cast<int>(logicalStarts.size());
    wchar_t input[32]{};
    // A compact, native prompt implemented as a temporary child panel.
    HWND panel = CreateWindowExW(WS_EX_DLGMODALFRAME, L"STATIC", nullptr, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 300, 135, gMain, nullptr, gInstance, nullptr);
    SetWindowTextW(panel, L"Go to Line");
    RECT owner{}; GetWindowRect(gMain, &owner); SetWindowPos(panel, HWND_TOP, owner.left + (owner.right-owner.left-300)/2, owner.top + 150, 300, 135, SWP_SHOWWINDOW);
    HWND label = CreateWindowW(L"STATIC", (L"Line number (1–" + std::to_wstring(lines) + L"): ").c_str(), WS_CHILD | WS_VISIBLE, 14, 14, 255, 20, panel, nullptr, gInstance, nullptr);
    HWND edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_AUTOHSCROLL, 14, 38, 255, 24, panel, reinterpret_cast<HMENU>(1), gInstance, nullptr);
    HWND ok = CreateWindowW(L"BUTTON", L"Go", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 112, 72, 75, 26, panel, reinterpret_cast<HMENU>(IDOK), gInstance, nullptr);
    HWND cancel = CreateWindowW(L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE, 194, 72, 75, 26, panel, reinterpret_cast<HMENU>(IDCANCEL), gInstance, nullptr);
    for (HWND child : {label, edit, ok, cancel}) SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(gUiFont), TRUE);
    EnableWindow(gMain, FALSE); SetFocus(edit); bool done = false, accepted = false;
    while (!done && IsWindow(panel)) {
        MSG m{}; if (!GetMessageW(&m, nullptr, 0, 0)) break;
        if (m.hwnd == panel && m.message == WM_CLOSE) done = true;
        else if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) done = true;
        else if ((m.message == WM_KEYDOWN && m.wParam == VK_RETURN) ||
                 (m.message == WM_COMMAND && m.hwnd == panel && LOWORD(m.wParam) == IDOK)) {
            accepted = true; done = true;
        }
        else if (m.message == WM_COMMAND && m.hwnd == panel && LOWORD(m.wParam) == IDCANCEL) done = true;
        else { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    if (accepted) wcsncpy(input, ControlText(edit).c_str(), 31);
    DestroyWindow(panel); EnableWindow(gMain, TRUE); SetForegroundWindow(gMain);
    if (accepted) {
        wchar_t* end = nullptr; long line = wcstol(input, &end, 10);
        if (!*input || *end || line < 1 || line > lines) MessageBoxW(gMain, L"Enter a line number that exists in the document.", kProduct, MB_ICONINFORMATION);
        else {
            LONG pos = logicalStarts[static_cast<size_t>(line - 1)];
            CHARRANGE range{pos,pos}; SendMessageW(gEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&range));
            RECT editor{}; GetClientRect(gEdit, &editor);
            HDC dc = GetDC(gEdit); HGDIOBJ old = SelectObject(dc, gEditorFont); TEXTMETRICW metrics{}; GetTextMetricsW(dc, &metrics); SelectObject(dc, old); ReleaseDC(gEdit, dc);
            int visible = std::max(1L, (editor.bottom - editor.top) / std::max(1L, metrics.tmHeight));
            int first = static_cast<int>(SendMessageW(gEdit, EM_GETFIRSTVISIBLELINE, 0, 0));
            int visualLine = static_cast<int>(SendMessageW(gEdit, EM_LINEFROMCHAR, pos, 0));
            SendMessageW(gEdit, EM_LINESCROLL, 0, visualLine - first - visible / 2);
            SendMessageW(gEdit, EM_SCROLLCARET, 0, 0); SetFocus(gEdit);
        }
    }
}

void WriteU32(vector<uint8_t>& out, uint32_t value) { for (int i=0;i<4;++i) out.push_back(static_cast<uint8_t>(value >> (i*8))); }
void WriteI32(vector<uint8_t>& out, int32_t value) { WriteU32(out, static_cast<uint32_t>(value)); }
void WriteString(vector<uint8_t>& out, const wstring& value) {
    vector<uint8_t> bytes = WideToBytes(value, Encoding::Utf8); WriteU32(out, static_cast<uint32_t>(bytes.size())); out.insert(out.end(), bytes.begin(), bytes.end());
}

struct Reader {
    const vector<uint8_t>& data; size_t p = 0; bool ok = true;
    uint32_t u32() { if (p + 4 > data.size()) { ok=false; return 0; } uint32_t v=0; for(int i=0;i<4;++i) v|=uint32_t(data[p++])<<(i*8); return v; }
    int32_t i32() { return static_cast<int32_t>(u32()); }
    wstring str() { uint32_t n=u32(); if(!ok || n > 300u*1024u*1024u || p+n>data.size()){ok=false;return L"";} wstring s=Utf8ToWide(reinterpret_cast<const char*>(data.data()+p),n,false); p+=n; return s; }
};

bool SaveWorkspace(wstring& error) {
    SaveEditState();
    WINDOWPLACEMENT placement{};
    placement.length = sizeof(placement);
    GetWindowPlacement(gMain, &placement);
    RECT rect = placement.rcNormalPosition;
    vector<uint8_t> out{'N','F','W','2'};
    WriteI32(out, rect.left); WriteI32(out, rect.top); WriteI32(out, rect.right-rect.left); WriteI32(out, rect.bottom-rect.top);
    WriteU32(out, placement.showCmd == SW_SHOWMAXIMIZED ? 1u : 0u); WriteI32(out, gActive); WriteU32(out, static_cast<uint32_t>(gDocuments.size()));
    for (const auto& d : gDocuments) {
        WriteString(out,d.path); WriteString(out,d.name); WriteString(out,d.text); WriteU32(out,d.modified); WriteU32(out,static_cast<uint32_t>(d.encoding));
        WriteI32(out,d.selStart); WriteI32(out,d.selEnd); WriteI32(out,d.firstLine); WriteI32(out,d.hScroll);
    }
    wstring temp = DataFile(L"workspace.tmp"), final = DataFile(L"workspace.bin");
    if (!WriteWholeFile(temp, out, error)) return false;
    if (!MoveFileExW(temp.c_str(), final.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { error=WinError(); DeleteFileW(temp.c_str()); return false; }
    SaveRecent(); return true;
}

bool LoadWorkspace(RECT& geometry, bool& maximized) {
    vector<uint8_t> bytes; wstring ignored;
    if (!ReadWholeFile(DataFile(L"workspace.bin"), bytes, ignored) || bytes.size()<4 || memcmp(bytes.data(),"NFW2",4)!=0) return false;
    Reader r{bytes}; r.p=4; int x=r.i32(),y=r.i32(),w=r.i32(),h=r.i32(); maximized=r.u32()!=0; int active=r.i32(); uint32_t count=r.u32();
    if (!r.ok || count==0 || count>100 || w<kMinWidth || h<kMinHeight) return false;
    vector<Document> restored;
    for(uint32_t i=0;i<count;++i) {
        Document d; d.path=r.str(); d.name=r.str(); d.text=r.str(); d.modified=r.u32()!=0; uint32_t enc=r.u32(); d.selStart=r.i32(); d.selEnd=r.i32(); d.firstLine=r.i32(); d.hScroll=r.i32();
        if(!r.ok) break;
        if(enc>2 || d.name.empty()) continue;
        d.encoding=static_cast<Encoding>(enc);
        if(!d.path.empty() && !d.modified) { Document disk; if(LoadDocumentFile(d.path,disk,false)) { disk.selStart=d.selStart;disk.selEnd=d.selEnd;disk.firstLine=d.firstLine;disk.hScroll=d.hScroll;d=std::move(disk); } else d.modified=true; }
        else if(!d.path.empty() && GetFileAttributesW(d.path.c_str())==INVALID_FILE_ATTRIBUTES) d.modified=true;
        restored.push_back(std::move(d));
    }
    if(restored.empty()) return false;
    RECT work{}; SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    if(x+w<work.left+100 || x>work.right-100 || y+h<work.top+100 || y>work.bottom-100) { x=CW_USEDEFAULT;y=CW_USEDEFAULT;w=1000;h=700; }
    geometry={x,y,x+w,y+h}; gDocuments=std::move(restored); gActive=std::clamp(active,0,static_cast<int>(gDocuments.size())-1); return true;
}

HICON CreateProductIcon() {
    const int s=32; BITMAPV5HEADER bi{}; bi.bV5Size=sizeof(bi);bi.bV5Width=s;bi.bV5Height=-s;bi.bV5Planes=1;bi.bV5BitCount=32;bi.bV5Compression=BI_BITFIELDS;
    bi.bV5RedMask=0x00FF0000;bi.bV5GreenMask=0x0000FF00;bi.bV5BlueMask=0x000000FF;bi.bV5AlphaMask=0xFF000000;
    void* bits=nullptr; HDC dc=GetDC(nullptr); HBITMAP color=CreateDIBSection(dc,reinterpret_cast<BITMAPINFO*>(&bi),DIB_RGB_COLORS,&bits,nullptr,0); ReleaseDC(nullptr,dc);
    uint32_t* px=static_cast<uint32_t*>(bits); for(int y=0;y<s;++y) for(int x=0;x<s;++x) { bool inside=x>=3&&x<29&&y>=2&&y<30; px[y*s+x]=inside?0xFF7857D8:0; }
    for(int y=7;y<25;++y) for(int x=8;x<24;++x) if(x<10||x>21||y==7||y==24||((y==12||y==18)&&x<19)) px[y*s+x]=0xFFF4F0FF;
    HBITMAP mask=CreateBitmap(s,s,1,1,nullptr); ICONINFO info{TRUE,0,0,mask,color}; HICON icon=CreateIconIndirect(&info); DeleteObject(mask);DeleteObject(color);return icon;
}

void CreateMenus() {
    HMENU bar=CreateMenu(), file=CreatePopupMenu(), edit=CreatePopupMenu(); gRecentMenu=CreatePopupMenu(); gHelpMenu=CreatePopupMenu();
    gOptionsMenu=CreatePopupMenu();
    AppendMenuW(file,MF_STRING,ID_FILE_NEW,L"&New\tCtrl+N"); AppendMenuW(file,MF_STRING,ID_FILE_OPEN,L"&Open...\tCtrl+O"); AppendMenuW(file,MF_POPUP,reinterpret_cast<UINT_PTR>(gRecentMenu),L"Open &Recent");
    AppendMenuW(file,MF_SEPARATOR,0,nullptr); AppendMenuW(file,MF_STRING,ID_FILE_SAVE,L"&Save\tCtrl+S"); AppendMenuW(file,MF_STRING,ID_FILE_SAVE_AS,L"Save &As...\tCtrl+Shift+S");
    AppendMenuW(file,MF_SEPARATOR,0,nullptr); AppendMenuW(file,MF_STRING,ID_FILE_CLOSE,L"&Close Tab\tCtrl+W"); AppendMenuW(file,MF_STRING,ID_FILE_EXIT,L"E&xit\tAlt+F4");
    AppendMenuW(edit,MF_STRING,ID_EDIT_UNDO,L"&Undo\tCtrl+Z"); AppendMenuW(edit,MF_STRING,ID_EDIT_REDO,L"&Redo\tCtrl+Y"); AppendMenuW(edit,MF_SEPARATOR,0,nullptr);
    AppendMenuW(edit,MF_STRING,ID_EDIT_CUT,L"Cu&t\tCtrl+X"); AppendMenuW(edit,MF_STRING,ID_EDIT_COPY,L"&Copy\tCtrl+C"); AppendMenuW(edit,MF_STRING,ID_EDIT_PASTE,L"&Paste\tCtrl+V"); AppendMenuW(edit,MF_STRING,ID_EDIT_SELECT_ALL,L"Select &All\tCtrl+A");
    AppendMenuW(edit,MF_SEPARATOR,0,nullptr); AppendMenuW(edit,MF_STRING,ID_EDIT_FIND,L"&Find\tCtrl+F"); AppendMenuW(edit,MF_STRING,ID_EDIT_REPLACE,L"&Replace\tCtrl+H"); AppendMenuW(edit,MF_STRING,ID_EDIT_GOTO,L"&Go to Line...\tCtrl+G");
    AppendMenuW(gOptionsMenu,MF_STRING | (gWordWrap ? MF_CHECKED : MF_UNCHECKED),ID_WORD_WRAP,L"&Word wrap");
    AppendMenuW(gOptionsMenu,MF_STRING | (gKeepIndent ? MF_CHECKED : MF_UNCHECKED),ID_KEEP_INDENT,L"&Keep indent on Enter");
    gIndentMenu = CreatePopupMenu();
    for (int spaces = 1; spaces <= kMaxIndentSpaces; ++spaces) {
        wstring label = std::to_wstring(spaces) + (spaces == 1 ? L" space" : L" spaces");
        AppendMenuW(gIndentMenu, MF_STRING, ID_INDENT_FIRST + spaces - 1, label.c_str());
    }
    CheckMenuRadioItem(gIndentMenu, ID_INDENT_FIRST, ID_INDENT_LAST,
                       ID_INDENT_FIRST + gIndentSpaces - 1, MF_BYCOMMAND);
    AppendMenuW(gOptionsMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(gIndentMenu), L"&Spaces per Tab");
    AppendMenuW(gHelpMenu,MF_STRING,ID_HELP_SHORTCUTS,L"&Keyboard Shortcuts\tF1");
    AppendMenuW(gHelpMenu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(gHelpMenu,MF_STRING,ID_HELP_ABOUT,L"&About");
    AppendMenuW(bar,MF_POPUP,reinterpret_cast<UINT_PTR>(file),L"&File"); AppendMenuW(bar,MF_POPUP,reinterpret_cast<UINT_PTR>(edit),L"&Edit"); AppendMenuW(bar,MF_POPUP,reinterpret_cast<UINT_PTR>(gOptionsMenu),L"&Options"); AppendMenuW(bar,MF_POPUP,reinterpret_cast<UINT_PTR>(gHelpMenu),L"&Help");
    SetMenu(gMain,bar); RebuildRecentMenu();
}

void CreateFindBar() {
    gFindBar=CreateWindowW(L"STATIC",nullptr,WS_CHILD,0,0,0,0,gMain,nullptr,gInstance,nullptr);
    gFindText=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,0,0,0,0,gFindBar,reinterpret_cast<HMENU>(ID_FIND_TEXT),gInstance,nullptr);
    gReplaceText=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|ES_AUTOHSCROLL,0,0,0,0,gFindBar,reinterpret_cast<HMENU>(ID_REPLACE_TEXT),gInstance,nullptr);
    struct B{int id;const wchar_t* text;}; for(const B& b: vector<B>{{ID_FIND_PREV,L"Previous"},{ID_FIND_NEXT,L"Next"},{ID_REPLACE_ONE,L"Replace"},{ID_REPLACE_ALL,L"Replace All"},{ID_FIND_CLOSE,L"×"}})
        CreateWindowW(L"BUTTON",b.text,WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,0,0,0,0,gFindBar,reinterpret_cast<HMENU>(b.id),gInstance,nullptr);
    for(HWND child=GetWindow(gFindBar,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
        SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(gUiFont),TRUE);
        wchar_t className[16]{}; GetClassNameW(child, className, 16);
        if (_wcsicmp(className, L"Button") == 0) SetWindowSubclass(child, FindButtonSubclass, 1, 0);
    }
    SetWindowSubclass(gFindBar,FindBarSubclass,1,0);
    SetWindowSubclass(gFindText,FindEditSubclass,1,0); SetWindowSubclass(gReplaceText,FindEditSubclass,2,0);
}

int TabControlWidthFor(int clientWidth, int tabCount) {
    int areaRight = std::max(32, clientWidth);
    int desiredWidth = tabCount * 160 + 4;
    return desiredWidth + 32 <= areaRight ? desiredWidth : std::max(0, areaRight - 32);
}

void Layout() {
    if(!gMain)return;
    RECT rc{};GetClientRect(gMain,&rc);
    int statusTop=std::max(0L,rc.bottom-kStatusHeight);
    SetWindowPos(gStatus,HWND_TOP,0,statusTop,rc.right,
                 std::min<int>(kStatusHeight,rc.bottom),SWP_SHOWWINDOW);
    int lineCount = gEdit ? static_cast<int>(LogicalLineStarts(GetPositionAlignedEditText()).size()) : 1;
    int digits = 1; for (int n = lineCount; n >= 10; n /= 10) ++digits;
    int tabH=25, findH=IsWindowVisible(gFindBar)?38:0, gutterW=50 + std::max(0, digits - 3) * 8;
    int tabAreaRight = std::max(32L, rc.right);
    int tabCount = static_cast<int>(gDocuments.size());
    int desiredTabWidth = tabCount * 160 + 4;
    int tabControlWidth = TabControlWidthFor(rc.right, tabCount);
    bool tabsFit = tabControlWidth == desiredTabWidth;
    MoveWindow(gTabs,0,0,tabControlWidth,tabH,TRUE);
    EnsureTabScroller();
    if (tabCount == TabCtrl_GetItemCount(gTabs) && gActive >= 0 && gActive < tabCount) {
        RECT activeRect{}, viewport{};
        if (TabCtrl_GetItemRect(gTabs, gActive, &activeRect)) {
            GetClientRect(gTabs, &viewport);
            if (gTabScroller && IsWindowVisible(gTabScroller)) {
                RECT scroller{};
                GetWindowRect(gTabScroller, &scroller);
                MapWindowPoints(nullptr, gTabs, reinterpret_cast<POINT*>(&scroller), 2);
                viewport.right = std::min(viewport.right, scroller.left);
            }
            if (activeRect.left < viewport.left || activeRect.right > viewport.right) {
                // A resize does not scroll an already-selected native tab into view.
                TabCtrl_SetCurSel(gTabs, gActive == 0 ? tabCount - 1 : 0);
                TabCtrl_SetCurSel(gTabs, gActive);
            }
        }
    }
    int plusX = tabsFit ? tabControlWidth + 1 : tabAreaRight - 29;
    RECT oldPlus = gNewTabRect;
    gNewTabRect = {plusX, 1, plusX + 28, tabH - 1};
    InvalidateRect(gMain, &oldPlus, FALSE);
    InvalidateRect(gMain, &gNewTabRect, FALSE);
    UpdateTabTooltips();
    MoveWindow(gFindBar,0,tabH,rc.right,findH,TRUE);
    if(findH){int y=6,h=25,x=8;MoveWindow(gFindText,x,y,140,h,TRUE);x+=148;MoveWindow(GetDlgItem(gFindBar,ID_FIND_PREV),x,y,60,h,TRUE);x+=64;MoveWindow(GetDlgItem(gFindBar,ID_FIND_NEXT),x,y,55,h,TRUE);x+=59;
        if(gFindReplaceMode){MoveWindow(gReplaceText,x,y,130,h,TRUE);x+=134;MoveWindow(GetDlgItem(gFindBar,ID_REPLACE_ONE),x,y,65,h,TRUE);x+=69;MoveWindow(GetDlgItem(gFindBar,ID_REPLACE_ALL),x,y,75,h,TRUE);x+=79;}MoveWindow(GetDlgItem(gFindBar,ID_FIND_CLOSE),rc.right-38,y,28,h,TRUE);}
    int top=tabH+findH,bottom=statusTop;
    MoveWindow(gGutter,0,top,gutterW,std::max(0,bottom-top),TRUE);
    MoveWindow(gEdit,gutterW,top,std::max(0,static_cast<int>(rc.right)-gutterW),std::max(0,bottom-top),TRUE);
    // The editor's new width can change every wrapped display row without
    // changing the gutter's own rectangle, so repaint after RichEdit reflows.
    InvalidateRect(gGutter, nullptr, TRUE);
    int parts[4]={rc.right-430,rc.right-280,rc.right-145,-1};SendMessageW(gStatus,SB_SETPARTS,4,reinterpret_cast<LPARAM>(parts));UpdateStatus();
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch(msg) {
    case WM_CREATE: {
        gMain=hwnd; gDarkBrush=CreateSolidBrush(RGB(30,30,30));gFindBrush=CreateSolidBrush(RGB(225,225,225));
        gUiFont=CreateFontW(-13,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        gEditorFont=CreateFontW(-14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,FIXED_PITCH,L"Consolas");
        gStatusFont=CreateFontW(-12,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        // Size the native tab viewport before restored items and selection are inserted.
        // Inserting into a zero-width tab control leaves its initial scroll range stale.
        RECT initialClient{}; GetClientRect(hwnd, &initialClient);
        int initialTabWidth = TabControlWidthFor(initialClient.right,
            static_cast<int>(gDocuments.size()));
        gTabs=CreateWindowExW(0,WC_TABCONTROLW,L"",WS_CHILD|WS_VISIBLE|TCS_OWNERDRAWFIXED|TCS_FIXEDWIDTH|TCS_SINGLELINE,0,0,initialTabWidth,25,hwnd,nullptr,gInstance,nullptr);
        SendMessageW(gTabs,WM_SETFONT,reinterpret_cast<WPARAM>(gUiFont),TRUE);SendMessageW(gTabs,TCM_SETITEMSIZE,0,MAKELPARAM(160,25));
        gTabOriginal=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(gTabs,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(TabSubclass)));
        gGutter=CreateWindowW(kGutterClass,L"",WS_CHILD|WS_VISIBLE,0,0,0,0,hwnd,nullptr,gInstance,nullptr);
        gEdit=CreateWindowExW(0,MSFTEDIT_CLASS,L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|ES_MULTILINE|ES_WANTRETURN|ES_NOHIDESEL|ES_AUTOVSCROLL,0,0,0,0,hwnd,reinterpret_cast<HMENU>(500),gInstance,nullptr);
        auto* plainTextCallback = new PlainTextCallback;
        SendMessageW(gEdit, EM_SETOLECALLBACK, 0, reinterpret_cast<LPARAM>(plainTextCallback));
        plainTextCallback->Release();
        SendMessageW(gEdit,WM_SETFONT,reinterpret_cast<WPARAM>(gEditorFont),TRUE);SendMessageW(gEdit,EM_SETBKGNDCOLOR,0,RGB(30,30,30));SendMessageW(gEdit,EM_SETLIMITTEXT,0x7FFFFFFE,0);
        int tabStop=16;
        SendMessageW(gEdit,EM_SETEVENTMASK,0,ENM_CHANGE|ENM_SELCHANGE|ENM_SCROLL);
        SendMessageW(gEdit,EM_SETTABSTOPS,1,reinterpret_cast<LPARAM>(&tabStop));
        SetWordWrap(gWordWrap);
        SetWindowSubclass(gEdit,EditSubclass,1,0);
        gStatus=CreateWindowW(kStatusClass,L"Ready",WS_CHILD|WS_VISIBLE,0,0,0,0,hwnd,nullptr,gInstance,nullptr);SendMessageW(gStatus,WM_SETFONT,reinterpret_cast<WPARAM>(gStatusFont),TRUE);
        CreateFindBar();CreateMenus();CreateTabTooltips();DragAcceptFiles(hwnd,TRUE);Layout();return 0;}
    case WM_SIZE: Layout();return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{}; HDC dc=BeginPaint(hwnd,&paint);
        HBRUSH background=CreateSolidBrush(RGB(218,218,220));
        int saved = SaveDC(dc);
        if (!IsRectEmpty(&gNewTabRect)) ExcludeClipRect(dc, gNewTabRect.left,
            gNewTabRect.top, gNewTabRect.right, gNewTabRect.bottom);
        FillRect(dc,&paint.rcPaint,background);DeleteObject(background);
        RestoreDC(dc, saved);
        DrawNewTabGlyph(dc);EndPaint(hwnd,&paint);return 0;}
    case WM_LBUTTONDOWN: {
        POINT point{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        if(PtInRect(&gNewTabRect,point)){gNewTabPressed=true;SetCapture(hwnd);InvalidateRect(hwnd,&gNewTabRect,FALSE);return 0;}
        break;}
    case WM_MOUSEMOVE: {
        POINT point{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        bool hover=PtInRect(&gNewTabRect,point)!=FALSE;
        if(hover!=gNewTabHover){gNewTabHover=hover;InvalidateRect(hwnd,&gNewTabRect,FALSE);}
        TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,hwnd,0};TrackMouseEvent(&tracking);
        return 0;}
    case WM_MOUSELEAVE: if(gNewTabHover){gNewTabHover=false;InvalidateRect(hwnd,&gNewTabRect,FALSE);}return 0;
    case WM_LBUTTONUP: {
        if(gNewTabPressed){POINT point{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};bool activate=PtInRect(&gNewTabRect,point)!=FALSE;gNewTabPressed=false;if(GetCapture()==hwnd)ReleaseCapture();InvalidateRect(hwnd,&gNewTabRect,FALSE);if(activate)NewDocument();return 0;}
        break;}
    case WM_CAPTURECHANGED: if(gNewTabPressed){gNewTabPressed=false;InvalidateRect(hwnd,&gNewTabRect,FALSE);}break;
    case WM_SETCURSOR: if(LOWORD(lp)==HTCLIENT){POINT point{};GetCursorPos(&point);ScreenToClient(hwnd,&point);if(PtInRect(&gNewTabRect,point)){SetCursor(LoadCursor(nullptr,IDC_ARROW));return TRUE;}}break;
    case WM_GETMINMAXINFO: {auto* info=reinterpret_cast<MINMAXINFO*>(lp);info->ptMinTrackSize={kMinWidth,kMinHeight};return 0;}
    case WM_DRAWITEM:
        if(reinterpret_cast<DRAWITEMSTRUCT*>(lp)->hwndItem==gTabs){DrawTab(reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;}
        break;
    case WM_NOTIFY: {auto* h=reinterpret_cast<NMHDR*>(lp);if(h->hwndFrom==gEdit){if(h->code==EN_SELCHANGE){UpdateStatus();InvalidateRect(gGutter,nullptr,TRUE);if(!gMouseSelecting){KillTimer(hwnd,kFormatTimer);SetTimer(hwnd,kFormatTimer,90,nullptr);}} }break;}
    case WM_COMMAND: {
        int id=LOWORD(wp);
        if(HIWORD(wp)==EN_CHANGE && reinterpret_cast<HWND>(lp)==gEdit && !gLoading){++gEditChangeSerial;Document& d=gDocuments[gActive];d.text=GetEditText();d.modified=true;RefreshTab(gActive);UpdateTitle();UpdateStatus();KillTimer(hwnd,kFormatTimer);SetTimer(hwnd,kFormatTimer,280,nullptr);Layout();InvalidateRect(gGutter,nullptr,TRUE);return 0;}
        if(id==ID_KEEP_INDENT){gKeepIndent=!gKeepIndent;CheckMenuItem(gOptionsMenu,ID_KEEP_INDENT,MF_BYCOMMAND | (gKeepIndent ? MF_CHECKED : MF_UNCHECKED));SetFocus(gEdit);return 0;}
        if(id==ID_WORD_WRAP){SetFocus(gEdit);SetWordWrap(!gWordWrap);return 0;}
        if(id>=ID_INDENT_FIRST&&id<=ID_INDENT_LAST){SetIndentWidth(id-ID_INDENT_FIRST+1);SetFocus(gEdit);return 0;}
        if(id>=ID_RECENT_FIRST&&id<ID_RECENT_FIRST+10){size_t i=id-ID_RECENT_FIRST;if(i<gRecent.size())OpenPath(gRecent[i]);return 0;}
        switch(id){case ID_FILE_NEW:NewDocument();break;case ID_FILE_OPEN:OpenFilesDialog();break;case ID_FILE_SAVE:SaveDocument(gActive,false);break;case ID_FILE_SAVE_AS:SaveDocument(gActive,true);break;case ID_FILE_CLOSE:CloseDocument(gActive);break;case ID_FILE_EXIT:SendMessageW(hwnd,WM_CLOSE,0,0);break;
        case ID_RECENT_CLEAR:gRecent.clear();SaveRecent();RebuildRecentMenu();break;case ID_EDIT_UNDO:SendMessageW(gEdit,EM_UNDO,0,0);break;case ID_EDIT_REDO:SendMessageW(gEdit,EM_REDO,0,0);break;case ID_EDIT_CUT:SendMessageW(gEdit,WM_CUT,0,0);break;case ID_EDIT_COPY:SendMessageW(gEdit,WM_COPY,0,0);break;case ID_EDIT_PASTE:SendMessageW(gEdit,WM_PASTE,0,0);break;case ID_EDIT_DELETE:SendMessageW(gEdit,WM_CLEAR,0,0);break;case ID_EDIT_SELECT_ALL:SendMessageW(gEdit,EM_SETSEL,0,-1);break;
        case ID_EDIT_FIND:ShowFindBar(false);break;case ID_EDIT_REPLACE:ShowFindBar(true);break;case ID_EDIT_GOTO:ShowGoToLine();break;case ID_FIND_PREV:FindNext(false);break;case ID_FIND_NEXT:FindNext(true);break;case ID_REPLACE_ONE:ReplaceOne();break;case ID_REPLACE_ALL:ReplaceAll();break;case ID_FIND_CLOSE:HideFindBar();break;
        case ID_HELP_SHORTCUTS:MessageBoxW(hwnd,L"Keyboard shortcuts\n\nCtrl+N   New document\nCtrl+O   Open files\nCtrl+S   Save\nCtrl+Shift+S   Save As\nCtrl+W   Close tab\nCtrl+F   Find\nCtrl+H   Replace\nCtrl+G   Go to Line\nTab   Indent selected lines\nShift+Tab   Outdent selected lines\nSpace   Indent selected lines by one space\nShift+Space   Outdent selected lines by one space\nF1   This reference\n\nClick the + button to create a tab.\nDouble-click an unsaved tab to rename it.\nDrag tabs to reorder them.",L"Nexusflow Notepad — Keyboard Shortcuts",MB_ICONINFORMATION);break;
        case ID_HELP_ABOUT:MessageBoxW(hwnd,(wstring(kProduct)+L"\nVersion "+kVersion+L"\n\nA fast, distraction-free native Windows editor for plain text, notes, configuration, and source files. Includes tabs, search and replace, white text, encodings, recent files, and automatic workspace recovery.").c_str(),L"About Nexusflow Notepad",MB_ICONINFORMATION);break;}
        return 0;}
    case WM_INITMENUPOPUP: if(reinterpret_cast<HMENU>(wp)==gRecentMenu)RebuildRecentMenu();return 0;
    case WM_TIMER: if(wp==kFormatTimer){KillTimer(hwnd,kFormatTimer);ApplyEditorFormatting();}else if(wp==kNoticeTimer){KillTimer(hwnd,kNoticeTimer);SendMessageW(gStatus,SB_SETTEXTW,0,reinterpret_cast<LPARAM>(L"Ready"));}return 0;
    case WM_DROPFILES:{HDROP drop=reinterpret_cast<HDROP>(wp);UINT count=DragQueryFileW(drop,0xFFFFFFFF,nullptr,0);for(UINT i=0;i<count;++i){UINT n=DragQueryFileW(drop,i,nullptr,0);wstring p(n+1,L'\0');DragQueryFileW(drop,i,p.data(),n+1);p.resize(n);OpenPath(p);}DragFinish(drop);return 0;}
    case WM_CTLCOLORSTATIC:
        if(reinterpret_cast<HWND>(lp)==gFindBar){SetBkColor(reinterpret_cast<HDC>(wp),RGB(225,225,225));return reinterpret_cast<LRESULT>(gFindBrush);}
        break;
    case WM_CLOSE: if(!gExiting){wstring error;if(!SaveWorkspace(error)){int answer=MessageBoxW(hwnd,(L"The workspace could not be preserved:\n\n"+error+L"\n\nClose anyway without recovery?").c_str(),kProduct,MB_YESNO|MB_ICONERROR);if(answer!=IDYES)return 0;}gExiting=true;}DestroyWindow(hwnd);return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    gInstance=instance;SetProcessDPIAware();OleInitialize(nullptr);
    Gdiplus::GdiplusStartupInput gdiPlusInput;
    Gdiplus::GdiplusStartup(&gGdiPlusToken,&gdiPlusInput,nullptr);
    LoadLibraryW(L"Msftedit.dll");INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_TAB_CLASSES|ICC_BAR_CLASSES};InitCommonControlsEx(&controls);
    EnsureDataDirectory();LoadRecent();LoadIndentWidth();RECT geometry{CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT};bool maximized=false;
    if(!LoadWorkspace(geometry,maximized)){gDocuments.emplace_back();gActive=0;geometry={CW_USEDEFAULT,CW_USEDEFAULT,1000,700};}
    gAppIcon=reinterpret_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,32,32,LR_DEFAULTCOLOR));
    if(!gAppIcon)gAppIcon=CreateProductIcon();
    gSmallIcon=reinterpret_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,16,16,LR_DEFAULTCOLOR));
    if(!gSmallIcon)gSmallIcon=gAppIcon;
    WNDCLASSEXW gutter{};gutter.cbSize=sizeof(gutter);gutter.lpfnWndProc=GutterProc;gutter.hInstance=instance;gutter.lpszClassName=kGutterClass;gutter.hCursor=LoadCursor(nullptr,IDC_ARROW);RegisterClassExW(&gutter);
    WNDCLASSEXW status{};status.cbSize=sizeof(status);status.lpfnWndProc=StatusProc;status.hInstance=instance;status.lpszClassName=kStatusClass;status.hCursor=LoadCursor(nullptr,IDC_ARROW);status.hbrBackground=CreateSolidBrush(RGB(199,204,211));RegisterClassExW(&status);
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=MainProc;wc.hInstance=instance;wc.lpszClassName=kMainClass;wc.hCursor=LoadCursor(nullptr,IDC_IBEAM);wc.hbrBackground=CreateSolidBrush(RGB(218,218,220));wc.hIcon=gAppIcon;wc.hIconSm=gSmallIcon;RegisterClassExW(&wc);
    int x=geometry.left,y=geometry.top;
    int w=x==CW_USEDEFAULT?geometry.right:geometry.right-geometry.left;
    int h=y==CW_USEDEFAULT?geometry.bottom:geometry.bottom-geometry.top;
    gMain=CreateWindowExW(WS_EX_ACCEPTFILES,kMainClass,kProduct,WS_OVERLAPPEDWINDOW,x,y,w,h,nullptr,nullptr,instance,nullptr);if(!gMain){if(gGdiPlusToken)Gdiplus::GdiplusShutdown(gGdiPlusToken);OleUninitialize();return 1;}
    ShowWindow(gMain,maximized?SW_SHOWMAXIMIZED:show);
    // ShowWindow establishes the final client width, including maximized restores.
    // Populate the already-sized tab control before its first explicit paint.
    RefreshAllTabs();SelectDocument(gActive);Layout();
    InvalidateRect(gTabs,nullptr,FALSE);
    UpdateWindow(gMain);
    ACCEL accelerators[]={{FVIRTKEY|FCONTROL,'N',ID_FILE_NEW},{FVIRTKEY|FCONTROL,'O',ID_FILE_OPEN},{FVIRTKEY|FCONTROL,'S',ID_FILE_SAVE},{FVIRTKEY|FCONTROL|FSHIFT,'S',ID_FILE_SAVE_AS},{FVIRTKEY|FCONTROL,'W',ID_FILE_CLOSE},{FVIRTKEY|FCONTROL,'F',ID_EDIT_FIND},{FVIRTKEY|FCONTROL,'H',ID_EDIT_REPLACE},{FVIRTKEY|FCONTROL,'G',ID_EDIT_GOTO},{FVIRTKEY,VK_F1,ID_HELP_SHORTCUTS}};
    HACCEL table=CreateAcceleratorTableW(accelerators,static_cast<int>(std::size(accelerators)));MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){if(!TranslateAcceleratorW(gMain,table,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}DestroyAcceleratorTable(table);if(gGdiPlusToken)Gdiplus::GdiplusShutdown(gGdiPlusToken);OleUninitialize();return static_cast<int>(msg.wParam);
}
