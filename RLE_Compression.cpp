#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cassert>
#include <concepts>
#include <format>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <sstream>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")

// ═══════════════════════════════════════════════════════
//  CONTROL IDs
// ═══════════════════════════════════════════════════════

enum : int {
    ID_BTN_ENCODE = 101,
    ID_BTN_DECODE = 102,
    ID_BTN_CLEAR = 103,
    ID_BTN_COPY = 104,
    ID_EDIT_INPUT = 201,
    ID_EDIT_OUTPUT = 202,
    ID_STATIC_STATS = 301,
    ID_STATIC_IN_LBL = 302,
    ID_STATIC_OUT_LBL = 303,
    ID_TAB_CTRL = 401,
};

// ═══════════════════════════════════════════════════════
//  THEME  (dark industrial palette)
// ═══════════════════════════════════════════════════════

namespace Theme {
    constexpr COLORREF BG = RGB(18, 18, 24);   // near-black
    constexpr COLORREF PANEL = RGB(28, 28, 38);   // panel surface
    constexpr COLORREF ACCENT = RGB(92, 207, 167);  // mint green
    constexpr COLORREF ACCENT2 = RGB(255, 160, 80);  // amber
    constexpr COLORREF TEXT_MAIN = RGB(220, 220, 230);
    constexpr COLORREF TEXT_DIM = RGB(110, 110, 130);
    constexpr COLORREF EDIT_BG = RGB(12, 12, 18);
    constexpr COLORREF BORDER = RGB(50, 50, 70);
    constexpr COLORREF BTN_ENCODE = RGB(40, 160, 120);
    constexpr COLORREF BTN_DECODE = RGB(200, 110, 40);
    constexpr COLORREF BTN_CLEAR = RGB(60, 60, 80);
    constexpr COLORREF BTN_COPY = RGB(50, 80, 130);

    HFONT hFontMono = nullptr;
    HFONT hFontUI = nullptr;
    HFONT hFontTitle = nullptr;
    HFONT hFontSmall = nullptr;

    void Create() {
        hFontMono = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
        hFontUI = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, VARIABLE_PITCH | FF_SWISS, L"Segoe UI");
        hFontTitle = CreateFontW(20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, VARIABLE_PITCH | FF_SWISS, L"Segoe UI");
        hFontSmall = CreateFontW(13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, VARIABLE_PITCH | FF_SWISS, L"Segoe UI");
    }

    void Destroy() {
        if (hFontMono)  DeleteObject(hFontMono);
        if (hFontUI)    DeleteObject(hFontUI);
        if (hFontTitle) DeleteObject(hFontTitle);
        if (hFontSmall) DeleteObject(hFontSmall);
    }
}

// ═══════════════════════════════════════════════════════
//  RLE ENGINE  (same as console version)
// ═══════════════════════════════════════════════════════

template <typename T>
concept RLESymbol = std::equality_comparable<T> && std::copyable<T>;

template <RLESymbol T>
struct Run { T symbol; size_t count; };

template <RLESymbol T>
using Runs = std::vector<Run<T>>;

template <RLESymbol T>
[[nodiscard]] Runs<T> rle_encode(std::span<const T> input) {
    if (input.empty()) return {};
    Runs<T> runs;
    runs.reserve(input.size());
    T current = input[0]; size_t count = 1;
    for (const T& sym : input.subspan(1)) {
        if (sym == current) ++count;
        else { runs.push_back({ current, count }); current = sym; count = 1; }
    }
    runs.push_back({ current, count });
    runs.shrink_to_fit();
    return runs;
}

[[nodiscard]] Runs<char> rle_encode(std::string_view s) {
    return rle_encode(std::span<const char>{s.data(), s.size()});
}

template <RLESymbol T>
[[nodiscard]] std::vector<T> rle_decode(std::span<const Run<T>> runs) {
    const size_t total = std::accumulate(runs.begin(), runs.end(), size_t{ 0 },
        [](size_t a, const Run<T>& r) { return a + r.count; });
    std::vector<T> out; out.reserve(total);
    for (const auto& [sym, cnt] : runs)
        std::fill_n(std::back_inserter(out), cnt, sym);
    return out;
}

[[nodiscard]] std::string rle_decode_str(std::span<const Run<char>> runs) {
    auto v = rle_decode(runs);
    return { v.begin(), v.end() };
}

[[nodiscard]] std::optional<Runs<char>> parse_encoded(std::string_view line) {
    Runs<char> runs;
    size_t i = 0; const size_t n = line.size();
    while (i < n) {
        while (i < n && line[i] == ' ') ++i;
        if (i >= n) break;
        if (!std::isdigit((unsigned char)line[i])) return std::nullopt;
        size_t count = 0;
        while (i < n && std::isdigit((unsigned char)line[i]))
            count = count * 10 + (size_t)(line[i++] - '0');
        if (i >= n || count == 0) return std::nullopt;
        runs.push_back({ line[i++], count });
    }
    return runs;
}

std::string format_encoded(const Runs<char>& runs) {
    std::string out;
    for (const auto& [sym, cnt] : runs)
        out += std::format("{}{}  ", cnt, (sym >= 32 && sym < 127) ? sym : '?');
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

struct Stats {
    size_t orig_len, num_runs, unique_syms, max_run;
    char   max_sym;
    double ratio;
};

Stats compute_stats(std::string_view orig, const Runs<char>& runs) {
    auto max_it = std::ranges::max_element(runs, {}, [](const Run<char>& r) { return r.count; });
    std::vector<char> syms;
    std::ranges::transform(runs, std::back_inserter(syms), [](const Run<char>& r) { return r.symbol; });
    std::ranges::sort(syms);
    size_t unique = (size_t)(std::unique(syms.begin(), syms.end()) - syms.begin());
    return {
        orig.size(), runs.size(), unique,
        max_it->count, max_it->symbol,
        (double)(runs.size() * 9) / (double)orig.size()
    };
}

// ═══════════════════════════════════════════════════════
//  STRING HELPERS  (UTF-8 ↔ UTF-16)
// ═══════════════════════════════════════════════════════

std::wstring to_wide(std::string_view s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring ws(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), ws.data(), n);
    return ws;
}

std::string from_wide(std::wstring_view ws) {
    if (ws.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, ws.data(), (int)ws.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.data(), (int)ws.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::string GetEditText(HWND hEdit) {
    int len = GetWindowTextLengthW(hEdit);
    if (len == 0) return {};
    std::wstring ws(len + 1, L'\0');
    GetWindowTextW(hEdit, ws.data(), len + 1);
    ws.resize(len);
    return from_wide(ws);
}

void SetEditText(HWND hEdit, std::string_view text) {
    SetWindowTextW(hEdit, to_wide(text).c_str());
}

// ═══════════════════════════════════════════════════════
//  CUSTOM BUTTON DRAW
// ═══════════════════════════════════════════════════════

struct BtnInfo { int id; COLORREF color; const wchar_t* label; };
// Static table — avoids unordered_map enum key issues
static BtnInfo g_btnTable[4];
static int     g_btnCount = 0;

static BtnInfo* FindBtn(int id) {
    for (int i = 0; i < g_btnCount; ++i)
        if (g_btnTable[i].id == id) return &g_btnTable[i];
    return nullptr;
}

void DrawButton(LPDRAWITEMSTRUCT dis) {
    HDC dc = dis->hDC;
    RECT rc = dis->rcItem;
    int id = dis->CtlID;

    COLORREF base = RGB(60, 60, 80);
    const wchar_t* label = L"";
    if (BtnInfo* bi = FindBtn(id)) { base = bi->color; label = bi->label; }

    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool hover = (dis->itemState & ODS_HOTLIGHT) != 0;

    // Slightly lighten on hover/press
    auto lighten = [](COLORREF c, int d) {
        return RGB(min(255, GetRValue(c) + d), min(255, GetGValue(c) + d), min(255, GetBValue(c) + d));
        };
    COLORREF fill = pressed ? lighten(base, -20) : (hover ? lighten(base, 20) : base);

    HBRUSH hBrush = CreateSolidBrush(fill);
    FillRect(dc, &rc, hBrush);
    DeleteObject(hBrush);

    // Subtle border
    HPEN hPen = CreatePen(PS_SOLID, 1, lighten(fill, 40));
    HPEN hOld = (HPEN)SelectObject(dc, hPen);
    MoveToEx(dc, rc.left, rc.top, nullptr);
    LineTo(dc, rc.right - 1, rc.top);
    LineTo(dc, rc.right - 1, rc.bottom - 1);
    LineTo(dc, rc.left, rc.bottom - 1);
    LineTo(dc, rc.left, rc.top);
    SelectObject(dc, hOld);
    DeleteObject(hPen);

    // Label
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(235, 235, 245));
    SelectObject(dc, Theme::hFontUI);
    DrawTextW(dc, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

// ═══════════════════════════════════════════════════════
//  WINDOW STATE
// ═══════════════════════════════════════════════════════

struct AppState {
    HWND hWnd = nullptr;
    HWND hEditIn = nullptr;
    HWND hEditOut = nullptr;
    HWND hStats = nullptr;
    HWND hLblIn = nullptr;
    HWND hLblOut = nullptr;
    HWND hBtnEncode = nullptr;
    HWND hBtnDecode = nullptr;
    HWND hBtnClear = nullptr;
    HWND hBtnCopy = nullptr;

    // Subclass brushes
    HBRUSH hBrushBg = nullptr;
    HBRUSH hBrushPanel = nullptr;
    HBRUSH hBrushEdit = nullptr;
} App;

// ═══════════════════════════════════════════════════════
//  ACTIONS
// ═══════════════════════════════════════════════════════

void DoEncode() {
    std::string input = GetEditText(App.hEditIn);
    if (input.empty()) {
        SetEditText(App.hEditOut, "(no input)");
        SetEditText(App.hStats, "");
        return;
    }

    const auto runs = rle_encode(input);
    const auto enc_str = format_encoded(runs);
    const auto decoded = rle_decode_str(runs);
    const auto st = compute_stats(input, runs);

    SetEditText(App.hEditOut, enc_str);

    char sym = st.max_sym >= 32 ? st.max_sym : '?';
    std::string stats = std::format(
        "Original : {} chars\r\n"
        "Runs     : {}\r\n"
        "Unique   : {} symbols\r\n"
        "Longest  : {}x '{}'\r\n"
        "Ratio    : {:.1f}%  {}\r\n"
        "Lossless : {}",
        st.orig_len,
        st.num_runs,
        st.unique_syms,
        st.max_run, sym,
        st.ratio * 100.0,
        st.ratio < 1.0 ? "compressed" : "expanded (no long runs)",
        decoded == input ? "yes" : "MISMATCH - BUG!"
    );
    SetEditText(App.hStats, stats);
}

void DoDecode() {
    std::string input = GetEditText(App.hEditIn);
    if (input.empty()) {
        SetEditText(App.hEditOut, "(no input)");
        SetEditText(App.hStats, "");
        return;
    }

    // Handle multi-line encoded input
    Runs<char> all_runs;
    std::istringstream ss(input);
    std::string line;
    bool first = true;
    bool any_error = false;

    while (std::getline(ss, line)) {
        // Strip \r if present
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;

        auto result = parse_encoded(line);
        if (!result) { any_error = true; continue; }

        if (!first) all_runs.push_back({ '\n', 1 });
        for (auto& r : *result) all_runs.push_back(r);
        first = false;
    }

    if (all_runs.empty()) {
        SetEditText(App.hEditOut,
            any_error
            ? "Parse error: input doesn't look like RLE-encoded text.\r\n\r\nExpected format:  6A  5B  3C  10D"
            : "(no valid runs found)");
        SetEditText(App.hStats, "");
        return;
    }

    const std::string text = rle_decode_str(all_runs);
    SetEditText(App.hEditOut, text);

    std::string stats = std::format(
        "Runs decoded : {}\r\n"
        "Output length: {} chars{}",
        all_runs.size(),
        text.size(),
        any_error ? "\r\nWarning: some lines could not be parsed" : ""
    );
    SetEditText(App.hStats, stats);
}

void DoClear() {
    SetEditText(App.hEditIn, "");
    SetEditText(App.hEditOut, "");
    SetEditText(App.hStats, "");
    SetFocus(App.hEditIn);
}

void DoCopy() {
    std::string text = GetEditText(App.hEditOut);
    if (text.empty() || !OpenClipboard(App.hWnd)) return;
    EmptyClipboard();
    std::wstring ws = to_wide(text);
    size_t bytes = (ws.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (hMem) {
        memcpy(GlobalLock(hMem), ws.c_str(), bytes);
        GlobalUnlock(hMem);
        SetClipboardData(CF_UNICODETEXT, hMem);
    }
    CloseClipboard();
}

// ═══════════════════════════════════════════════════════
//  LAYOUT  — reposition controls on resize
// ═══════════════════════════════════════════════════════

void Layout(int W, int H) {
    const int pad = 14;
    const int gap = 10;
    const int btnH = 34;
    const int lblH = 20;
    const int statsH = 120;

    // Button row at top
    int bw = (W - pad * 2 - gap * 3) / 4;
    int by = pad;
    MoveWindow(App.hBtnEncode, pad, by, bw, btnH, TRUE);
    MoveWindow(App.hBtnDecode, pad + bw + gap, by, bw, btnH, TRUE);
    MoveWindow(App.hBtnClear, pad + (bw + gap) * 2, by, bw, btnH, TRUE);
    MoveWindow(App.hBtnCopy, pad + (bw + gap) * 3, by, bw, btnH, TRUE);

    // Two edit panels side by side
    int ey = by + btnH + gap + lblH;
    int ew = (W - pad * 2 - gap) / 2;
    int eh = H - ey - gap - statsH - gap - pad;

    MoveWindow(App.hLblIn, pad, by + btnH + gap, ew, lblH, TRUE);
    MoveWindow(App.hLblOut, pad + ew + gap, by + btnH + gap, ew, lblH, TRUE);
    MoveWindow(App.hEditIn, pad, ey, ew, eh, TRUE);
    MoveWindow(App.hEditOut, pad + ew + gap, ey, ew, eh, TRUE);

    // Stats panel at bottom
    int sy = ey + eh + gap;
    MoveWindow(App.hStats, pad, sy, W - pad * 2, statsH, TRUE);
}

// ═══════════════════════════════════════════════════════
//  SUBCLASS PROC  — paint edit & static controls
// ═══════════════════════════════════════════════════════

LRESULT CALLBACK EditSubclassProc(HWND hWnd, UINT msg, WPARAM wParam,
    LPARAM lParam, UINT_PTR, DWORD_PTR) {
    return DefSubclassProc(hWnd, msg, wParam, lParam);
}

// ═══════════════════════════════════════════════════════
//  WINDOW PROCEDURE
// ═══════════════════════════════════════════════════════

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {

    case WM_CREATE: {
        App.hWnd = hWnd;

        // Background brushes
        App.hBrushBg = CreateSolidBrush(Theme::BG);
        App.hBrushPanel = CreateSolidBrush(Theme::PANEL);
        App.hBrushEdit = CreateSolidBrush(Theme::EDIT_BG);

        // Register custom button colors
        g_btnCount = 0;
        g_btnTable[g_btnCount++] = { ID_BTN_ENCODE, Theme::BTN_ENCODE, L"ENCODE" };
        g_btnTable[g_btnCount++] = { ID_BTN_DECODE, Theme::BTN_DECODE, L"DECODE" };
        g_btnTable[g_btnCount++] = { ID_BTN_CLEAR,  Theme::BTN_CLEAR,  L"CLEAR" };
        g_btnTable[g_btnCount++] = { ID_BTN_COPY,   Theme::BTN_COPY,   L"COPY OUTPUT" };

        // Buttons (owner-draw)
        auto MakeBtn = [&](int id, int x, int y) -> HWND {
            return CreateWindowExW(0, L"BUTTON", L"",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                x, y, 100, 34, hWnd, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
            };
        App.hBtnEncode = MakeBtn(ID_BTN_ENCODE, 0, 0);
        App.hBtnDecode = MakeBtn(ID_BTN_DECODE, 0, 0);
        App.hBtnClear = MakeBtn(ID_BTN_CLEAR, 0, 0);
        App.hBtnCopy = MakeBtn(ID_BTN_COPY, 0, 0);

        // Labels
        auto MakeLbl = [&](int id, const wchar_t* txt) -> HWND {
            HWND h = CreateWindowExW(0, L"STATIC", txt,
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                0, 0, 100, 20, hWnd, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
            SendMessageW(h, WM_SETFONT, (WPARAM)Theme::hFontSmall, TRUE);
            return h;
            };
        App.hLblIn = MakeLbl(ID_STATIC_IN_LBL, L"INPUT  —  type or paste text / encoded string");
        App.hLblOut = MakeLbl(ID_STATIC_OUT_LBL, L"OUTPUT  —  result appears here");

        // Edit boxes
        auto MakeEdit = [&](int id, bool readOnly) -> HWND {
            DWORD style = WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN;
            if (readOnly) style |= ES_READONLY;
            HWND h = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                style, 0, 0, 100, 100, hWnd,
                (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
            SendMessageW(h, WM_SETFONT, (WPARAM)Theme::hFontMono, TRUE);
            return h;
            };
        App.hEditIn = MakeEdit(ID_EDIT_INPUT, false);
        App.hEditOut = MakeEdit(ID_EDIT_OUTPUT, true);

        // Stats panel
        App.hStats = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
            0, 0, 100, 100, hWnd,
            (HMENU)(INT_PTR)ID_STATIC_STATS, GetModuleHandleW(nullptr), nullptr);
        SendMessageW(App.hStats, WM_SETFONT, (WPARAM)Theme::hFontMono, TRUE);

        // Tooltip hint in input box
        SetEditText(App.hEditIn,
            "Paste your paragraph here to ENCODE it.\r\n\r\n"
            "  — or —\r\n\r\n"
            "Paste RLE-encoded text (e.g.  6A  5B  3C  10D) to DECODE it.");

        return 0;
    }

    case WM_SIZE: {
        int W = LOWORD(lParam), H = HIWORD(lParam);
        if (W > 0 && H > 0) Layout(W, H);
        return 0;
    }

    case WM_COMMAND: {
        switch (LOWORD(wParam)) {
        case ID_BTN_ENCODE: DoEncode(); break;
        case ID_BTN_DECODE: DoDecode(); break;
        case ID_BTN_CLEAR:  DoClear();  break;
        case ID_BTN_COPY:   DoCopy();   break;
        }
        return 0;
    }

    case WM_DRAWITEM: {
        DrawButton((LPDRAWITEMSTRUCT)lParam);
        return TRUE;
    }

                    // Colour the background
    case WM_ERASEBKGND: {
        HDC dc = (HDC)wParam;
        RECT rc; GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, App.hBrushBg);
        return TRUE;
    }

                      // Colour child controls
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        SetBkColor(dc, Theme::EDIT_BG);
        SetTextColor(dc, Theme::TEXT_MAIN);
        return (LRESULT)App.hBrushEdit;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);

        // Title bar area background
        RECT rc; GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, App.hBrushBg);

        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_GETMINMAXINFO: {
        auto* mmi = (MINMAXINFO*)lParam;
        mmi->ptMinTrackSize = { 680, 500 };
        return 0;
    }

    case WM_DESTROY:
        DeleteObject(App.hBrushBg);
        DeleteObject(App.hBrushPanel);
        DeleteObject(App.hBrushEdit);
        Theme::Destroy();
        PostQuitMessage(0);
        return 0;

    case WM_KEYDOWN:
        if (wParam == VK_RETURN && GetAsyncKeyState(VK_CONTROL) & 0x8000)
            DoEncode();
        return 0;
    }

    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// ═══════════════════════════════════════════════════════
//  ENTRY POINT
// ═══════════════════════════════════════════════════════

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int nCmdShow) {
    // Enable visual styles (buttons, common controls)
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_WIN95_CLASSES };
    InitCommonControlsEx(&icc);

    Theme::Create();

    // Register window class
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"RLEToolWnd";
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassExW(&wc);

    // Create main window
    HWND hWnd = CreateWindowExW(
        0, L"RLEToolWnd",
        L"RLE Compression Tool — C++20",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        920, 660,
        nullptr, nullptr, hInst, nullptr);

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    // Message loop
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}