#include "Online.h"
#include <algorithm>
#include <future>
#include <thread>
#include <windows.h>
#include <commctrl.h>
#include <windowsx.h>
#include <gdiplus.h>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
using std::wstring;
using std::wstring_view;

constexpr int width = 640, height = 502;
constexpr int regionId = 101, phoneId = 102, estimateId = 103, clearId = 105;
constexpr COLORREF background = RGB(244,246,251), ink = RGB(24,33,61),
    muted = RGB(85,99,128), blue = RGB(68,80,215), white = RGB(255,255,255);
HWND combo, edit, submit, clearButton;
HFONT body, captionFont, title, amount, strong, digits;
int dpi;
Result result;
wstring place, source = L"自动更新";
OnlineData online;
std::future<OnlineData> pending;
ULONGLONG started = 0;
bool waiting = false, readingCache = false;
constexpr UINT_PTR pollTimer = 1, hourlyTimer = 2;
constexpr UINT licenseCommand = 0x1F00;

int px(int value) { return MulDiv(value, dpi, 96); }

const Region& selected() {
    auto index = static_cast<size_t>(SendMessage(combo, CB_GETCURSEL, 0, 0));
    return regions()[index < regions().size() ? index : 0];
}

HFONT font(int size, int weight, const wchar_t* face = L"Microsoft YaHei UI") {
    return CreateFont(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

void label(HDC dc, HFONT face, COLORREF color, int x, int y, int w, int h,
           wstring_view text, UINT align = DT_LEFT) {
    RECT bounds{px(x), px(y), px(x+w), px(y+h)};
    auto old = SelectObject(dc, face);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawText(dc, text.data(), static_cast<int>(text.size()), &bounds,
             align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}

void box(HDC dc, int x, int y, int w, int h, int radius, COLORREF color) {
    using namespace Gdiplus;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.ScaleTransform(dpi / 96.f, dpi / 96.f);
    GraphicsPath path;
    int d = radius * 2;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x+w-d, y, d, d, 270, 90);
    path.AddArc(x+w-d, y+h-d, d, d, 0, 90);
    path.AddArc(x, y+h-d, d, d, 90, 90);
    path.CloseFigure();
    SolidBrush brush(Color(GetRValue(color), GetGValue(color), GetBValue(color)));
    g.FillPath(&brush, &path);
}

void paint(HDC dc) {
    RECT rect{0,0,px(width),px(height)};
    SetDCBrushColor(dc, background);
    FillRect(dc, &rect, GetStockBrush(DC_BRUSH));
    box(dc, 28, 23, 42, 42, 12, blue);
    for (int i = 0; i < 9; ++i)
        box(dc, 39 + i%3*8, 34 + i/3*8, 4, 4, 2, i == 8 ? RGB(115,242,206) : white);
    label(dc, title, ink, 84, 21, 320, 44, L"手机号码估价");
    box(dc, 476, 29, 136, 30, 15, RGB(218,244,235));
    box(dc, 490, 41, 7, 7, 3, RGB(0,139,101));
    label(dc, captionFont, RGB(10,106,83), 506, 29, 102, 30, source);

    box(dc, 28, 88, 584, 206, 18, RGB(228,232,243));
    box(dc, 28, 86, 584, 206, 18, white);
    label(dc, strong, ink, 52, 102, 230, 29, L"国家或地区");
    label(dc, strong, ink, 300, 102, 180, 29, L"手机号码");
    label(dc, captionFont, muted, 485, 102, 103, 29, wstring(selected().lengths) + L" 位", DT_RIGHT);
    bool focused = GetFocus() == edit;
    bool error = !result.error.empty();
    box(dc, 300, 136, 288, 44, 9, error ? RGB(199,56,67) : focused ? blue : RGB(198,205,221));
    int inset = focused ? 2 : 1;
    box(dc, 300+inset, 136+inset, 288-inset*2, 44-inset*2, 8, white);
    label(dc, captionFont, error ? RGB(182,40,55) : muted, 52, 184, 536, 30,
        error ? result.error : L"可粘贴带 " + wstring(selected().code) + L" 的国际号码，支持空格、括号和短横线");

    box(dc, 28, 314, 584, 142, 18, ink);
    // A quiet signal motif keeps the price and rule explanation unobstructed.
    constexpr int bars[] = {12,26,18,42,64,36,21,46,28,14};
    for (int i = 0; i < 10; ++i)
        box(dc, 470+i*12, 379-bars[i]/2, 6, bars[i], 3,
            i == 4 ? RGB(104,228,210) : RGB(83,99,164));
    label(dc, captionFont, RGB(183,196,228), 52, 327, 80, 26, L"参考估值");
    if (!result.price.empty()) {
        label(dc, captionFont, RGB(151,229,217), 142, 327, 320, 26, place);
        label(dc, amount, white, 50, 353, 410, 53, result.price);
        label(dc, captionFont, RGB(210,218,243), 52, 411, 530, 28, result.reasons);
    } else {
        label(dc, title, white, 52, 355, 395, 48, waiting ? L"正在查询号段…" : error ? L"请检查号码" : L"等待估价");
        label(dc, captionFont, RGB(210,218,243), 52, 411, 510, 28, L"估价后将显示号段信息和加分规则");
    }
    label(dc, captionFont, muted, 28, 461, 584, 34, L"仅按数字规律估算，实际成交价及当前运营商请另行核实。", DT_CENTER);
}

void drawButton(const DRAWITEMSTRUCT& item) {
    bool primary = item.CtlID == estimateId;
    int w = primary ? 406 : 116;
    bool down = item.itemState & ODS_SELECTED;
    FillRect(item.hDC, &item.rcItem, GetStockBrush(WHITE_BRUSH));
    box(item.hDC, 0, 0, w-1, 45, 10, primary ? (down ? RGB(48,55,166) : blue)
        : (down ? RGB(217,222,240) : RGB(237,240,249)));
    label(item.hDC, strong, primary ? white : ink, 0, 0, w, 45,
          primary ? L"开始估价    Enter" : L"清空   Esc", DT_CENTER);
    if (item.itemState & ODS_FOCUS) {
        RECT r = item.rcItem;
        InflateRect(&r, -px(5), -px(5));
        DrawFocusRect(item.hDC, &r);
    }
}

void bufferedPaint(HWND window, void (*draw)(HDC)) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(window, &ps);
    RECT rect;
    GetClientRect(window, &rect);
    auto buffer = CreateCompatibleDC(dc);
    auto bitmap = CreateCompatibleBitmap(dc, rect.right, rect.bottom);
    if (buffer && bitmap) {
        auto old = SelectObject(buffer, bitmap);
        draw(buffer);
        BitBlt(dc, 0, 0, rect.right, rect.bottom, buffer, 0, 0, SRCCOPY);
        SelectObject(buffer, old);
    } else draw(dc);
    if (bitmap) DeleteObject(bitmap);
    if (buffer) DeleteDC(buffer);
    EndPaint(window, &ps);
}

void drawRegion(HDC dc) {
    RECT rect;
    GetClientRect(combo, &rect);
    FillRect(dc, &rect, GetStockBrush(WHITE_BRUSH));
    bool active = GetFocus() == combo;
    int border = active ? 2 : 1;
    box(dc, 0, 0, 231, 43, 9, active ? blue : RGB(198,205,221));
    box(dc, border, border, 231-2*border, 43-2*border, 8, white);
    const auto& r = selected();
    label(dc, strong, blue, 12, 0, 56, 44, r.code);
    label(dc, body, ink, 70, 0, 125, 44, r.name.substr(0, r.name.find(L' ')));
    label(dc, strong, muted, 196, 0, 30, 44, L"⌄", DT_CENTER);
}

constexpr int visibleRows = 8;

void fitRegionList() {
    RECT field;
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetWindowRect(combo, &field) ||
        !GetMonitorInfo(MonitorFromWindow(combo, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    const auto& work = monitor.rcWork;
    int available = (std::max)(work.bottom - field.bottom, field.top - work.top);
    int row = static_cast<int>(SendMessage(combo, CB_GETITEMHEIGHT, 0, 0));
    if (row > 0) {
        int count = std::clamp((available - px(8)) / row, 1, visibleRows);
        SendMessage(combo, CB_SETMINVISIBLE, count, 0);
    }
}

LRESULT CALLBACK comboProc(HWND control, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        bufferedPaint(control, drawRegion);
        return 0;
    case WM_PRINTCLIENT:
    case WM_PRINT:
        drawRegion(reinterpret_cast<HDC>(wp));
        return 0;
    case WM_MOUSEMOVE:
    case WM_MOUSELEAVE:
        // The closed field has no separate native hot zones. Preserve drag selection.
        if (GetCapture() != control && !SendMessage(control, CB_GETDROPPEDSTATE, 0, 0))
            return 0;
        break;
    }
    auto value = DefSubclassProc(control, msg, wp, lp);
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == CB_SETCURSEL)
        InvalidateRect(control, nullptr, FALSE);
    return value;
}

void createControls(HWND window) {
    body = font(15, FW_NORMAL);
    captionFont = font(14, FW_NORMAL);
    strong = font(16, FW_BOLD);
    title = font(24, FW_BOLD);
    digits = font(19, FW_NORMAL, L"Segoe UI");
    amount = font(38, FW_BOLD, L"Segoe UI");
    auto child = [&](const wchar_t* type, const wchar_t* text, int id, DWORD style,
                     int x, int y, int w, int h, HFONT face) {
        HWND control = CreateWindow(type, text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style,
            px(x), px(y), px(w), px(h), window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
            GetModuleHandle(nullptr), nullptr);
        SendMessage(control, WM_SETFONT, reinterpret_cast<WPARAM>(face), FALSE);
        return control;
    };
    combo = child(L"COMBOBOX", L"", regionId, CBS_DROPDOWNLIST | WS_VSCROLL, 52, 136, 232, 330, body);
    for (const auto& r : regions()) {
        auto item = wstring(r.code) + L"   " + wstring(r.name.substr(0, r.name.find(L' ')));
        SendMessage(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
    }
    SendMessage(combo, CB_SETITEMHEIGHT, -1, px(44) - 6);
    SendMessage(combo, CB_SETITEMHEIGHT, 0, px(30));
    SendMessage(combo, CB_SETMINVISIBLE, visibleRows, 0);
    SendMessage(combo, CB_SETCURSEL, 0, 0);
    SetWindowSubclass(combo, comboProc, 1, 0);
    edit = child(L"EDIT", L"", phoneId, ES_AUTOHSCROLL, 312, 145, 264, 27, digits);
    SendMessage(edit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"输入或粘贴号码"));
    submit = child(L"BUTTON", L"开始估价", estimateId, BS_OWNERDRAW, 52, 223, 406, 46, strong);
    clearButton = child(L"BUTTON", L"清空", clearId, BS_OWNERDRAW, 472, 223, 116, 46, strong);
}


void finishEstimate(HWND window) {
    waiting = false;

    wstring input(GetWindowTextLength(edit) + 1, 0);
    input.resize(GetWindowText(edit, input.data(), static_cast<int>(input.size())));
    result = lookup(online, selected(), input, place, source);
    if (!result.error.empty()) SetFocus(edit);
    InvalidateRect(window, nullptr, FALSE);
}

void startLoad(HWND window, bool network) {
    if (pending.valid()) return;
    readingCache = !network;
    std::packaged_task<OnlineData()> task([network] {
        return loadData(cache::directory(), network);
    });
    pending = task.get_future();
    try { std::thread(std::move(task)).detach(); }
    catch (const std::system_error&) { pending = {}; return; }
    if (!SetTimer(window, pollTimer, 80, nullptr)) pending = {};
}

void beginEstimate(HWND window) {
    if (waiting) return;
    if (!pending.valid() || GetWindowTextLength(edit) == 0 || !online.empty()) {
        finishEstimate(window);
        return;
    }
    started = GetTickCount64();
    result = {};
    waiting = true;
    source = readingCache ? L"读取缓存" : L"正在联网";
}

void pollLoad(HWND window) {
    if (!pending.valid()) return;
    if (pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        KillTimer(window, pollTimer);
        try {
            auto next = pending.get();
            if (!next.empty() || online.empty()) online = std::move(next);
        } catch (const std::exception&) { online.needsRefresh = true; }
        if (readingCache && online.needsRefresh) {
            startLoad(window, true);
            if (waiting) source = L"正在联网";
        }
        if (waiting && (!online.empty() || !pending.valid())) finishEstimate(window);
    }
    if (waiting && GetTickCount64() - started >= 5000) finishEstimate(window);
}

INT_PTR CALLBACK licenseProc(HWND dialog, UINT msg, WPARAM wp, LPARAM) {
    if (msg == WM_INITDIALOG) {
        auto resource = FindResource(nullptr, MAKEINTRESOURCE(102), RT_RCDATA);
        auto bytes = static_cast<const char*>(LockResource(LoadResource(nullptr, resource)));
        if (bytes) {
            wstring text;
            for (DWORD i = 0; i < SizeofResource(nullptr, resource); ++i) {
                if (bytes[i] == '\n' && (!i || bytes[i-1] != '\r')) text += L'\r';
                text += static_cast<unsigned char>(bytes[i]);
            }
            SetDlgItemText(dialog, 104, text.c_str());
        }
        SetFocus(GetDlgItem(dialog, IDOK));
        return FALSE;
    }
    if (msg == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
        EndDialog(dialog, 0);
        return TRUE;
    }
    return FALSE;
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_CREATE:
        createControls(window);
        AppendMenu(GetSystemMenu(window, FALSE), MF_STRING, licenseCommand, L"第三方许可");
        startLoad(window, false);
        SetTimer(window, hourlyTimer, 60 * 60 * 1000, nullptr);
        return 0;
    case WM_SETFOCUS:
        SetFocus(edit);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SYSCOMMAND:
        if ((wp & 0xfff0) == licenseCommand) {
            DialogBox(GetModuleHandle(nullptr), MAKEINTRESOURCE(103), window, licenseProc);
            return 0;
        }
        break;
    case WM_TIMER:
        if (wp == pollTimer) pollLoad(window);
        if (wp == hourlyTimer) startLoad(window, true);
        return 0;
    case WM_PRINTCLIENT:
        paint(reinterpret_cast<HDC>(wp));
        return 0;
    case WM_PAINT:
        bufferedPaint(window, paint);
        return 0;
    case WM_DRAWITEM:
        drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));
        return TRUE;
    case WM_COMMAND: {
        int id = LOWORD(wp), event = HIWORD(wp);
        if (id == regionId && event == CBN_DROPDOWN) {
            fitRegionList();
            return 0;
        }
        if (id == estimateId && event == BN_CLICKED) {
            beginEstimate(window);
        } else if ((id == clearId && event == BN_CLICKED) ||
                   (id == regionId && event == CBN_SELCHANGE) || (id == phoneId && event == EN_CHANGE)) {
            if (id == regionId) InvalidateRect(combo, nullptr, FALSE);
            waiting = false;

            source = L"自动更新";
            result = {};
            if (id == clearId) {
                SetWindowText(edit, L"");
                SetFocus(edit);
            }
        }
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    case WM_DESTROY:
        for (auto face : {body, captionFont, strong, title, amount, digits}) DeleteObject(face);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(window, message, wp, lp);
}

bool shortcut(const MSG& msg) {
    if (msg.message != WM_KEYDOWN || SendMessage(combo, CB_GETDROPPEDSTATE, 0, 0)) return false;
    if (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE) {
        SendMessage(msg.wParam == VK_ESCAPE || msg.hwnd == clearButton ? clearButton : submit, BM_CLICK, 0, 0);
    } else if (msg.wParam == 'A' && msg.hwnd == edit && GetKeyState(VK_CONTROL) < 0) {
        SendMessage(edit, EM_SETSEL, 0, -1);
    } else if (msg.wParam == VK_TAB) {
        SetFocus(GetNextDlgTabItem(GetParent(edit), GetFocus(), GetKeyState(VK_SHIFT) < 0));
    } else return false;
    return true;
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    SetProcessDPIAware();
    dpi = GetDpiForSystem();
    InitCommonControls();
    Gdiplus::GdiplusStartupInput startup;
    ULONG_PTR token;
    if (Gdiplus::GdiplusStartup(&token, &startup, nullptr) != Gdiplus::Ok) return 1;
    WNDCLASS wc{};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"PhoneEstimatorWindowClass";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClass(&wc);
    DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT bounds{0,0,px(width),px(height)};
    AdjustWindowRect(&bounds, style, FALSE);
    auto window = CreateWindow(wc.lpszClassName, L"手机号码估价", style, CW_USEDEFAULT, CW_USEDEFAULT,
        bounds.right-bounds.left, bounds.bottom-bounds.top, nullptr, nullptr, instance, nullptr);
    if (window) {
        ShowWindow(window, show);
        SetFocus(edit);
        MSG msg{};
        while (GetMessage(&msg, nullptr, 0, 0) > 0) {
            if (shortcut(msg)) continue;
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    Gdiplus::GdiplusShutdown(token);
    return window ? 0 : 1;
}
