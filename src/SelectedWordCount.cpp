// Copyright (C) 2026 antanij
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details: <https://www.gnu.org/licenses/>.
//
// SelectedWordCount - Notepad++ plugin
// Counts the words in the current selection (all selections, including
// rectangular/column and multi-selections) and shows the result in the
// status bar. With nothing selected, it counts the whole document.
//
// Commands (Plugins > Selected Word Count):
//   1. Count Words in Selection      Ctrl+Alt+Shift+W   -> status bar
//   2. Word Count Details...         (assignable)       -> popup panel
//   3. Live Count in Status Bar      (toggle, saved)    -> updates as you select
//
// Self-contained: the few Notepad++ / Scintilla definitions needed are below.

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <stdint.h>
#include <wchar.h>
#include <string>

// ---------------------------------------------------------------------------
// Notepad++ plugin interface (from PluginInterface.h / Notepad_plus_msgs.h)
// ---------------------------------------------------------------------------
struct NppData {
    HWND _nppHandle;
    HWND _scintillaMainHandle;
    HWND _scintillaSecondHandle;
};

typedef void(__cdecl *PFUNCPLUGINCMD)();

struct ShortcutKey {
    bool _isCtrl;
    bool _isAlt;
    bool _isShift;
    UCHAR _key;
};

const int nbChar = 64;
struct FuncItem {
    wchar_t _itemName[nbChar];
    PFUNCPLUGINCMD _pFunc;
    int _cmdID;
    bool _init2Check;
    ShortcutKey *_pShKey;
};

// Only the header of the notification is read, so the plugin does not depend
// on the exact SCNotification layout (which changed in Notepad++ 8.3).
struct SCNotificationHeader {
    NMHDR nmhdr;
};

#define NPPMSG                     (WM_USER + 1000)
#define NPPM_GETCURRENTSCINTILLA   (NPPMSG + 4)
#define NPPM_GETCURRENTLANGTYPE    (NPPMSG + 5)
#define NPPM_SETSTATUSBAR          (NPPMSG + 24)
#define NPPM_SETMENUITEMCHECK      (NPPMSG + 40)
#define NPPM_GETPLUGINSCONFIGDIR   (NPPMSG + 46)
#define NPPM_GETLANGUAGEDESC       (NPPMSG + 84)
#define STATUSBAR_DOC_TYPE 0

#define NPPN_FIRST            1000
#define NPPN_READY            (NPPN_FIRST + 1)
#define NPPN_SHUTDOWN         (NPPN_FIRST + 9)
#define NPPN_BUFFERACTIVATED  (NPPN_FIRST + 10)
#define NPPN_LANGCHANGED      (NPPN_FIRST + 11)

// Scintilla
#define SCI_GETLENGTH            2006
#define SCI_GETCODEPAGE          2137
#define SCI_LINEFROMPOSITION     2166
#define SCI_GETCHARACTERPOINTER  2520
#define SCI_GETSELECTIONS        2570
#define SCI_GETSELECTIONNSTART   2585
#define SCI_GETSELECTIONNEND     2587
#define SCN_UPDATEUI             2007
#define SCN_MODIFIED             2008
#define SC_CP_UTF8               65001

// ---------------------------------------------------------------------------
// Plugin state
// ---------------------------------------------------------------------------
static const wchar_t PLUGIN_NAME[] = L"Selected Word Count";
enum { CMD_COUNT = 0, CMD_DETAILS, CMD_SEP, CMD_LIVE, CMD_SEP2, CMD_ABOUT, NB_FUNC };

static NppData g_npp;
static FuncItem g_funcItem[NB_FUNC];
static ShortcutKey g_countKey = { true, true, true, 'W' };  // Ctrl+Alt+Shift+W
static HINSTANCE g_hModule;
static bool g_live = false;
static bool g_ready = false;
static bool g_dirty = true;
static std::wstring g_iniPath;

// Cache so live mode only recounts when something actually changed.
struct SelKey { HWND sci; intptr_t n, start, end, len; };
static SelKey g_lastKey = { 0, -1, -1, -1, -1 };

// ---------------------------------------------------------------------------
// Counting
// ---------------------------------------------------------------------------
struct Counts {
    long long words = 0;
    long long chars = 0;     // characters (code points), including spaces/newlines
    long long nonSpace = 0;  // characters excluding whitespace
    long long lines = 0;
    long long ranges = 0;
    bool wholeDoc = false;
};

static bool isSpaceCp(uint32_t c) {
    if (c == ' ' || (c >= 0x09 && c <= 0x0D)) return true;
    switch (c) {
        case 0x85: case 0xA0: case 0x1680: case 0x2028: case 0x2029:
        case 0x202F: case 0x205F: case 0x3000: case 0xFEFF: return true;
    }
    return c >= 0x2000 && c <= 0x200B;
}

// Characters written without spaces between words (CJK ideographs, kana):
// each one counts as a word, like Microsoft Word does.
static bool isCjkCp(uint32_t c) {
    return (c >= 0x3040 && c <= 0x30FF) ||   // Hiragana, Katakana
           (c >= 0x3400 && c <= 0x4DBF) ||   // CJK Ext A
           (c >= 0x4E00 && c <= 0x9FFF) ||   // CJK Unified
           (c >= 0xF900 && c <= 0xFAFF) ||   // CJK Compatibility
           (c >= 0x20000 && c <= 0x3FFFF);   // CJK Ext B+
}

// Does this character make a token a "word"? (Tokens made only of
// punctuation or symbols, such as "-", "--", "//" or "...", are not counted.)
static bool isWordCp(uint32_t c) {
    if (c < 0x80) return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                         (c >= 'a' && c <= 'z') || c == '_';
    if (c >= 0xA1 && c <= 0xBF) return false;           // Latin-1 punct/symbols
    if (c == 0xD7 || c == 0xF7) return false;           // multiplication, division
    if (c >= 0x2010 && c <= 0x2BFF) return false;       // general punct, arrows, math, boxes
    if (c >= 0x3000 && c <= 0x303F) return false;       // CJK punctuation
    if (c >= 0xFE30 && c <= 0xFE4F) return false;       // CJK compatibility forms
    if (c >= 0xFF01 && c <= 0xFF0F) return false;       // fullwidth punctuation
    if (c >= 0x1F000 && c <= 0x1FAFF) return false;     // emoji & pictographs
    return true;
}

// Decode one UTF-8 code point starting at p (bounded by end).
static uint32_t nextCp(const unsigned char *&p, const unsigned char *end) {
    unsigned char b = *p++;
    if (b < 0x80) return b;
    int extra; uint32_t cp;
    if ((b & 0xE0) == 0xC0)      { extra = 1; cp = b & 0x1F; }
    else if ((b & 0xF0) == 0xE0) { extra = 2; cp = b & 0x0F; }
    else if ((b & 0xF8) == 0xF0) { extra = 3; cp = b & 0x07; }
    else return 0xFFFD;
    while (extra-- > 0 && p < end && (*p & 0xC0) == 0x80) cp = (cp << 6) | (*p++ & 0x3F);
    return cp;
}

static void countRange(const char *text, intptr_t from, intptr_t to, bool utf8, Counts &c) {
    const unsigned char *p = reinterpret_cast<const unsigned char *>(text) + from;
    const unsigned char *end = reinterpret_cast<const unsigned char *>(text) + to;
    bool inToken = false, tokenHasWord = false;
    while (p < end) {
        uint32_t cp = utf8 ? nextCp(p, end) : *p++;   // ANSI: bytes >= 0x80 count as letters
        c.chars++;
        if (isSpaceCp(cp)) {
            if (inToken && tokenHasWord) c.words++;
            inToken = tokenHasWord = false;
            continue;
        }
        c.nonSpace++;
        if (utf8 && isCjkCp(cp)) {
            if (inToken && tokenHasWord) c.words++;
            c.words++;
            inToken = tokenHasWord = false;
            continue;
        }
        inToken = true;
        if (!tokenHasWord && (!utf8 && cp >= 0x80 ? true : isWordCp(cp))) tokenHasWord = true;
    }
    if (inToken && tokenHasWord) c.words++;
}

static HWND currentScintilla() {
    int which = -1;
    ::SendMessage(g_npp._nppHandle, NPPM_GETCURRENTSCINTILLA, 0, (LPARAM)&which);
    if (which == -1) return NULL;
    return which == 0 ? g_npp._scintillaMainHandle : g_npp._scintillaSecondHandle;
}

static Counts countSelection(HWND sci, bool wholeDocIfEmpty) {
    Counts c;
    if (!sci) return c;
    const char *text = (const char *)::SendMessage(sci, SCI_GETCHARACTERPOINTER, 0, 0);
    if (!text) return c;
    const bool utf8 = ::SendMessage(sci, SCI_GETCODEPAGE, 0, 0) == SC_CP_UTF8;

    intptr_t n = (intptr_t)::SendMessage(sci, SCI_GETSELECTIONS, 0, 0);
    for (intptr_t i = 0; i < n; ++i) {
        intptr_t s = (intptr_t)::SendMessage(sci, SCI_GETSELECTIONNSTART, i, 0);
        intptr_t e = (intptr_t)::SendMessage(sci, SCI_GETSELECTIONNEND, i, 0);
        if (e <= s) continue;
        c.ranges++;
        countRange(text, s, e, utf8, c);
        intptr_t l1 = (intptr_t)::SendMessage(sci, SCI_LINEFROMPOSITION, s, 0);
        intptr_t l2 = (intptr_t)::SendMessage(sci, SCI_LINEFROMPOSITION, e, 0);
        c.lines += l2 - l1 + 1;
    }
    if (c.ranges == 0 && wholeDocIfEmpty) {
        intptr_t len = (intptr_t)::SendMessage(sci, SCI_GETLENGTH, 0, 0);
        countRange(text, 0, len, utf8, c);
        c.lines = (intptr_t)::SendMessage(sci, SCI_LINEFROMPOSITION, len, 0) + 1;
        c.wholeDoc = true;
    }
    return c;
}

// ---------------------------------------------------------------------------
// Status bar
// ---------------------------------------------------------------------------
static std::wstring withCommas(long long v) {
    std::wstring s = std::to_wstring(v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, L",");
    return s;
}

static std::wstring languageDesc() {
    int lang = 0;
    ::SendMessage(g_npp._nppHandle, NPPM_GETCURRENTLANGTYPE, 0, (LPARAM)&lang);
    LRESULT len = ::SendMessage(g_npp._nppHandle, NPPM_GETLANGUAGEDESC, lang, 0);
    if (len <= 0 || len > 1024) return L"";
    std::wstring buf(len + 1, L'\0');
    ::SendMessage(g_npp._nppHandle, NPPM_GETLANGUAGEDESC, lang, (LPARAM)&buf[0]);
    buf.resize(wcslen(buf.c_str()));
    return buf;
}

static void showInStatusBar(const Counts &c) {
    std::wstring msg = languageDesc();
    if (!msg.empty()) msg += L"  |  ";
    if (c.wholeDoc) {
        msg += L"Document: " + withCommas(c.words) + (c.words == 1 ? L" word" : L" words");
    } else {
        msg += L"Selected: " + withCommas(c.words) + (c.words == 1 ? L" word" : L" words");
        if (c.ranges > 1) msg += L" (" + withCommas(c.ranges) + L" ranges)";
    }
    ::SendMessage(g_npp._nppHandle, NPPM_SETSTATUSBAR, STATUSBAR_DOC_TYPE, (LPARAM)msg.c_str());
}

static void restoreStatusBar() {
    std::wstring desc = languageDesc();
    ::SendMessage(g_npp._nppHandle, NPPM_SETSTATUSBAR, STATUSBAR_DOC_TYPE, (LPARAM)desc.c_str());
}

static void liveUpdate(bool force) {
    HWND sci = currentScintilla();
    if (!sci) return;
    SelKey k = { sci, 0, 0, 0, 0 };
    k.n = (intptr_t)::SendMessage(sci, SCI_GETSELECTIONS, 0, 0);
    k.start = (intptr_t)::SendMessage(sci, SCI_GETSELECTIONNSTART, 0, 0);
    k.end = (intptr_t)::SendMessage(sci, SCI_GETSELECTIONNEND, k.n - 1, 0);
    k.len = (intptr_t)::SendMessage(sci, SCI_GETLENGTH, 0, 0);
    bool same = k.sci == g_lastKey.sci && k.n == g_lastKey.n && k.start == g_lastKey.start &&
                k.end == g_lastKey.end && k.len == g_lastKey.len;
    if (same && !g_dirty && !force) return;
    g_lastKey = k;
    g_dirty = false;
    // Live mode counts the selection only; with no selection it counts the whole
    // document, unless the document is very large (then use the menu command).
    bool hasSel = !(k.n == 1 && k.start == k.end);
    bool docOk = k.len <= 4 * 1024 * 1024;
    if (!hasSel && !docOk) { restoreStatusBar(); return; }
    showInStatusBar(countSelection(sci, true));
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------
static void loadSettings() {
    wchar_t dir[MAX_PATH] = { 0 };
    ::SendMessage(g_npp._nppHandle, NPPM_GETPLUGINSCONFIGDIR, MAX_PATH, (LPARAM)dir);
    if (dir[0]) {
        g_iniPath = std::wstring(dir) + L"\\SelectedWordCount.ini";
        g_live = ::GetPrivateProfileIntW(L"Settings", L"LiveCount", 0, g_iniPath.c_str()) != 0;
    }
}

static void saveSettings() {
    if (!g_iniPath.empty())
        ::WritePrivateProfileStringW(L"Settings", L"LiveCount", g_live ? L"1" : L"0", g_iniPath.c_str());
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------
static void cmdCount() {
    showInStatusBar(countSelection(currentScintilla(), true));
}

static void cmdDetails() {
    HWND sci = currentScintilla();
    Counts sel = countSelection(sci, false);
    Counts doc;
    {
        const char *text = sci ? (const char *)::SendMessage(sci, SCI_GETCHARACTERPOINTER, 0, 0) : NULL;
        if (text) {
            bool utf8 = ::SendMessage(sci, SCI_GETCODEPAGE, 0, 0) == SC_CP_UTF8;
            intptr_t len = (intptr_t)::SendMessage(sci, SCI_GETLENGTH, 0, 0);
            countRange(text, 0, len, utf8, doc);
            doc.lines = (intptr_t)::SendMessage(sci, SCI_LINEFROMPOSITION, len, 0) + 1;
        }
    }
    std::wstring m;
    if (sel.ranges > 0) {
        m += L"SELECTION";
        if (sel.ranges > 1) m += L" (" + withCommas(sel.ranges) + L" ranges)";
        m += L"\n  Words:\t\t\t" + withCommas(sel.words);
        m += L"\n  Characters:\t\t" + withCommas(sel.chars);
        m += L"\n  Characters (no spaces):\t" + withCommas(sel.nonSpace);
        m += L"\n  Lines:\t\t\t" + withCommas(sel.lines);
        m += L"\n\n";
    } else {
        m += L"No text selected.\n\n";
    }
    m += L"WHOLE DOCUMENT";
    m += L"\n  Words:\t\t\t" + withCommas(doc.words);
    m += L"\n  Characters:\t\t" + withCommas(doc.chars);
    m += L"\n  Characters (no spaces):\t" + withCommas(doc.nonSpace);
    m += L"\n  Lines:\t\t\t" + withCommas(doc.lines);
    ::MessageBoxW(g_npp._nppHandle, m.c_str(), L"Word Count", MB_OK | MB_ICONINFORMATION);
    doc.wholeDoc = true;
    showInStatusBar(sel.ranges > 0 ? sel : doc);
}

static void cmdToggleLive() {
    g_live = !g_live;
    ::SendMessage(g_npp._nppHandle, NPPM_SETMENUITEMCHECK, g_funcItem[CMD_LIVE]._cmdID, g_live);
    saveSettings();
    if (g_live) liveUpdate(true); else restoreStatusBar();
}

static void cmdAbout() {
    ::MessageBoxW(g_npp._nppHandle,
        L"Selected Word Count 1.0.1\n\n"
        L"Counts the words in the current selection (including column and\n"
        L"multi-selections). With nothing selected, counts the whole document.\n\n"
        L"A word is a run of non-space characters containing at least one\n"
        L"letter or digit; each CJK character counts as one word.\n\n"
        L"Default shortcut: Ctrl+Alt+Shift+W\n"
        L"Change it in Settings > Shortcut Mapper > Plugin commands.",
        L"About Selected Word Count", MB_OK | MB_ICONINFORMATION);
}

static void setCommand(int i, const wchar_t *name, PFUNCPLUGINCMD f, ShortcutKey *sk, bool check) {
    lstrcpynW(g_funcItem[i]._itemName, name, nbChar);
    g_funcItem[i]._pFunc = f;
    g_funcItem[i]._init2Check = check;
    g_funcItem[i]._pShKey = sk;
}

// ---------------------------------------------------------------------------
// Exports
// ---------------------------------------------------------------------------
extern "C" {

__declspec(dllexport) BOOL isUnicode() { return TRUE; }

__declspec(dllexport) void setInfo(NppData data) {
    g_npp = data;
    loadSettings();
    setCommand(CMD_COUNT,   L"Count Words in Selection",   cmdCount,      &g_countKey, false);
    setCommand(CMD_DETAILS, L"Word Count Details...",      cmdDetails,    NULL,        false);
    setCommand(CMD_SEP,     L"",                           NULL,          NULL,        false);
    setCommand(CMD_LIVE,    L"Live Count in Status Bar",   cmdToggleLive, NULL,        g_live);
    setCommand(CMD_SEP2,    L"",                           NULL,          NULL,        false);
    setCommand(CMD_ABOUT,   L"About...",                   cmdAbout,      NULL,        false);
}

__declspec(dllexport) const wchar_t *getName() { return PLUGIN_NAME; }

__declspec(dllexport) FuncItem *getFuncsArray(int *nbF) {
    *nbF = NB_FUNC;
    return g_funcItem;
}

__declspec(dllexport) void beNotified(SCNotificationHeader *n) {
    const UINT code = n->nmhdr.code;
    const HWND from = (HWND)n->nmhdr.hwndFrom;
    if (from == g_npp._nppHandle) {
        switch (code) {
            case NPPN_READY:    g_ready = true; if (g_live) liveUpdate(true); break;
            case NPPN_SHUTDOWN: g_ready = false; break;
            case NPPN_BUFFERACTIVATED:
            case NPPN_LANGCHANGED:
                g_dirty = true;
                if (g_live && g_ready) liveUpdate(true);
                break;
        }
        return;
    }
    if (!g_live || !g_ready) return;
    if (from != g_npp._scintillaMainHandle && from != g_npp._scintillaSecondHandle) return;
    if (code == SCN_MODIFIED) g_dirty = true;
    else if (code == SCN_UPDATEUI && from == currentScintilla()) liveUpdate(false);
}

__declspec(dllexport) LRESULT messageProc(UINT, WPARAM, LPARAM) { return TRUE; }

}  // extern "C"

BOOL APIENTRY DllMain(HINSTANCE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_hModule = hModule;
        ::DisableThreadLibraryCalls(hModule);
    }
    return TRUE;
}
