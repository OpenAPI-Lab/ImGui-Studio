#include "setup_paint.hpp"

#include <commctrl.h>
#include <uxtheme.h>
#include <windowsx.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cwchar>
#include <initializer_list>
#include <memory>

namespace setup {
namespace {
constexpr UINT_PTR hostSubclass = 1;
constexpr UINT_PTR pageSubclass = 2;
constexpr UINT_PTR buttonSubclass = 3;
constexpr UINT_PTR editSubclass = 4;
constexpr UINT_PTR progressTimer = 7;
constexpr UINT refreshLayout = WM_APP + 23;

// NSIS stock resource IDs and the stable creation order of our nsDialogs controls.
constexpr int back = 3;
constexpr int firstCustom = 1200;
constexpr int nativeIntro = 1006;
constexpr int nativeProgress = 1004;
constexpr int nativeStatus = 1030;
constexpr int nativeBrowse = 1001;
constexpr int nativePath = 1019;
constexpr int nativeRequired = 1023;
constexpr int nativeAvailable = 1024;
constexpr int nativeDetails = 1027;
constexpr int nativeList = 1016;

enum class ButtonRole : UINT_PTR { Primary, Secondary, Check, LicenseLink, Browse };

struct Wizard {
    Wizard(HWND window, const std::wstring& directory, std::wstring release, bool spanish)
        : host(window), artwork(directory), version(std::move(release)), spanish(spanish) {
        fieldBrush = CreateSolidBrush(Theme::field);
        bodyBrush = CreateSolidBrush(Theme::surface);
    }
    ~Wizard() {
        if (fieldBrush) DeleteObject(fieldBrush);
        if (bodyBrush) DeleteObject(bodyBrush);
    }
    std::wstring_view tr(std::wstring_view english, std::wstring_view español) const {
        return spanish ? español : english;
    }

    HWND host;
    HWND page{};
    Artwork artwork;
    std::wstring version;
    bool spanish;
    Page screen{Page::Welcome};
    RECT root{};
    RECT content{};
    float scale{1};
    HBRUSH fieldBrush{};
    HBRUSH bodyBrush{};
    int pressedCaption{-1};
    int hoverCaption{-1};
    bool draggingLicense{};
    int coreKiB{};
    int sampleKiB{};
};

std::unique_ptr<Wizard> wizard;

std::wstring label(HWND window) {
    if (!window) return {};
    std::array<wchar_t, 1024> text{};
    GetWindowTextW(window, text.data(), static_cast<int>(text.size()));
    return text.data();
}

std::wstring buttonText(HWND window) {
    auto text = label(window);
    std::erase(text, L'&');
    if (text.starts_with(L"< ")) text.erase(0, 2);
    if (text.ends_with(L" >")) text.resize(text.size() - 2);
    return text;
}

HWND item(HWND parent, int id) {
    return GetDlgItem(parent, id);
}

void place(HWND window, Rect logical, float scale, int x = 0, int y = 0) {
    if (!window) return;
    const auto units = [scale](int value) { return static_cast<int>(std::lround(static_cast<float>(value) * scale)); };
    const auto left = units(logical.x);
    const auto top = units(logical.y);
    SetWindowPos(window, nullptr, x + left, y + top, units(logical.x + logical.w) - left,
                 units(logical.y + logical.h) - top, SWP_NOZORDER | SWP_NOACTIVATE);
}

int logicalSize(int pixels, float scale) {
    return static_cast<int>(std::lround(static_cast<float>(pixels) / scale));
}

float dpiScale(HWND window) {
    using GetDpi = UINT(WINAPI*)(HWND);
    const auto getDpi = reinterpret_cast<GetDpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    const auto dpi = getDpi ? getDpi(window) : 96U;
    return static_cast<float>(dpi ? dpi : 96U) / 96;
}

bool pointerInside(HWND window) {
    POINT pointer{};
    RECT rect{};
    return GetCursorPos(&pointer) && GetWindowRect(window, &rect) && PtInRect(&rect, pointer);
}

LRESULT CALLBACK drawButton(HWND window, UINT message, WPARAM key, LPARAM param, UINT_PTR id, DWORD_PTR data) {
    if (!wizard) return DefSubclassProc(window, message, key, param);
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(window, drawButton, id);
        return DefSubclassProc(window, message, key, param);
    }
    const auto role = static_cast<ButtonRole>(data);
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT) {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        RECT client{};
        GetClientRect(window, &client);
        const Rect rect{0, 0, logicalSize(client.right, wizard->scale), logicalSize(client.bottom, wizard->scale)};
        const bool focused = GetFocus() == window;
        const bool enabled = IsWindowEnabled(window);
        const bool hovered = enabled && pointerInside(window);
        const auto state = SendMessageW(window, BM_GETSTATE, 0, 0);
        {
            Canvas canvas(window, dc, wizard->artwork, wizard->scale);
            const auto background = role == ButtonRole::Check && wizard->screen == Page::Components ? Theme::field : Theme::surface;
            canvas.surface(background);
            if (role == ButtonRole::Check) {
                const bool checked = SendMessageW(window, BM_GETCHECK, 0, 0) == BST_CHECKED;
                canvas.checkbox({3, (rect.h - 19) / 2, 19, 19}, checked, enabled, focused, hovered);
                int labelX = 36;
                if (wizard->screen == Page::Components) {
                    constexpr std::array<wchar_t, 3> icons{iconCode, iconScreen, iconList};
                    const int index = GetDlgCtrlID(window) - firstCustom - 1;
                    if (index >= 0 && index < static_cast<int>(icons.size()))
                        canvas.glyph({28, 0, 33, rect.h}, icons[static_cast<size_t>(index)], 28);
                    labelX = 67;
                }
                canvas.text({labelX, 0, rect.w - labelX, rect.h}, buttonText(window), 14,
                            enabled ? Theme::text : Theme::muted, wizard->screen == Page::Components);
            } else if (role == ButtonRole::LicenseLink) {
                canvas.text(rect, buttonText(window), 13, hovered || focused ? Theme::text : RGB(125, 192, 255));
            } else if (role == ButtonRole::Browse) {
                canvas.button(rect, L"", false, enabled, hovered, (state & BST_PUSHED) != 0, focused);
                canvas.glyph(rect, iconFolder, 23);
            } else {
                canvas.button(rect, buttonText(window), role == ButtonRole::Primary, enabled, hovered,
                              (state & BST_PUSHED) != 0, focused);
                if (enabled && role == ButtonRole::Primary && wizard->screen != Page::Finish)
                    canvas.glyph({rect.w - 36, 0, 20, rect.h}, iconChevronRight, 15, Theme::text);
                if (enabled && GetDlgCtrlID(window) == back)
                    canvas.glyph({20, 0, 20, rect.h}, iconChevronRight, 15, Theme::text, true);
            }
        }
        EndPaint(window, &paint);
        return 0;
    }
    if (message == WM_MOUSEMOVE) {
        TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, window, 0};
        TrackMouseEvent(&tracking);
    }
    const auto result = DefSubclassProc(window, message, key, param);
    switch (message) {
    case WM_ENABLE: case WM_SETTEXT: case WM_SETFOCUS: case WM_KILLFOCUS: case BM_SETCHECK:
    case WM_MOUSEMOVE: case WM_MOUSELEAVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_KEYUP:
        InvalidateRect(window, nullptr, FALSE);
        break;
    default:
        break;
    }
    return result;
}

void button(HWND parent, int id, Rect rect, ButtonRole role, int x = 0, int y = 0) {
    const auto window = item(parent, id);
    if (!window) return;
    place(window, rect, wizard->scale, x, y);
    SetWindowSubclass(window, drawButton, buttonSubclass, static_cast<DWORD_PTR>(role));
    ShowWindow(window, SW_SHOWNA);
    InvalidateRect(window, nullptr, FALSE);
}

void hideChildrenExcept(HWND parent, std::initializer_list<int> visible) {
    for (auto child = GetWindow(parent, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        if (std::find(visible.begin(), visible.end(), GetDlgCtrlID(child)) == visible.end())
            ShowWindow(child, SW_HIDE);
}

void progressValues(int& percent, std::wstring& status) {
    const auto bar = item(wizard->page, nativeProgress);
    const auto top = SendMessageW(bar, PBM_GETRANGE, FALSE, 0);
    const auto bottom = SendMessageW(bar, PBM_GETRANGE, TRUE, 0);
    const auto position = SendMessageW(bar, PBM_GETPOS, 0, 0);
    percent = top > bottom ? std::clamp(static_cast<int>(100LL * (position - bottom) / (top - bottom)), 0, 100) : 0;
    status = label(item(wizard->page, nativeStatus));
    if (status.empty()) status = label(item(wizard->page, nativeIntro));
    if (status.empty()) status = wizard->tr(L"Preparing files…", L"Preparando archivos…");
}

constexpr UINT paragraph = DT_LEFT | DT_WORDBREAK | DT_NOPREFIX;
constexpr UINT singleLine = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
constexpr Rect licenseTrack{461, 96, 6, 144};

struct ScrollRange { int current; int maximum; int thumb; };

void reflowLicense(HWND edit) {
    const auto length = GetWindowTextLengthW(edit);
    if (!length) return;
    std::wstring source(static_cast<size_t>(length) + 1, L'\0');
    source.resize(static_cast<size_t>(GetWindowTextW(edit, source.data(), length + 1)));
    std::wstring display;
    display.reserve(source.size());
    std::wstring_view rest{source};
    bool paragraphBreak = false;
    while (!rest.empty()) {
        const auto end = rest.find(L'\n');
        auto line = rest.substr(0, end);
        if (!line.empty() && line.back() == L'\r') line.remove_suffix(1);
        rest = end == std::wstring_view::npos ? std::wstring_view{} : rest.substr(end + 1);
        if (line.empty()) {
            paragraphBreak = true;
            continue;
        }
        if (!display.empty()) display += paragraphBreak ? L"\r\n\r\n" : L" ";
        display += line;
        paragraphBreak = false;
    }
    SetWindowTextW(edit, display.c_str());
    SendMessageW(edit, EM_SETSEL, 0, 0);
}

ScrollRange licenseScroll(HWND edit) {
    const auto lines = static_cast<int>(SendMessageW(edit, EM_GETLINECOUNT, 0, 0));
    const auto first = static_cast<int>(SendMessageW(edit, EM_GETFIRSTVISIBLELINE, 0, 0));
    RECT client{};
    GetClientRect(edit, &client);
    const auto dc = GetDC(edit);
    const auto font = reinterpret_cast<HFONT>(SendMessageW(edit, WM_GETFONT, 0, 0));
    const auto previous = font ? SelectObject(dc, font) : nullptr;
    TEXTMETRIC metric{};
    GetTextMetricsW(dc, &metric);
    if (previous) SelectObject(dc, previous);
    ReleaseDC(edit, dc);
    const int visible = std::max(1, static_cast<int>(client.bottom / std::max(1L, metric.tmHeight)));
    return {first, std::max(0, lines - visible), std::clamp(licenseTrack.h * visible / std::max(1, lines), 24, licenseTrack.h)};
}

LRESULT CALLBACK licenseEdit(HWND window, UINT message, WPARAM key, LPARAM param, UINT_PTR id, DWORD_PTR) {
    if (!wizard) return DefSubclassProc(window, message, key, param);
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, licenseEdit, id);
    if (message == WM_ERASEBKGND) {
        RECT area{};
        GetClientRect(window, &area);
        FillRect(reinterpret_cast<HDC>(key), &area, wizard->fieldBrush);
        return 1;
    }
    if (message == WM_MOUSEWHEEL && wizard->screen == Page::License) {
        int lines = -3 * GET_WHEEL_DELTA_WPARAM(key) / WHEEL_DELTA;
        if (lines) SendMessageW(window, EM_LINESCROLL, 0, lines);
        InvalidateRect(GetParent(window), nullptr, FALSE);
        return 0;
    }
    const auto result = DefSubclassProc(window, message, key, param);
    if (message == WM_KEYDOWN || message == EM_LINESCROLL || message == EM_SCROLLCARET)
        InvalidateRect(GetParent(window), nullptr, FALSE);
    return result;
}

void prepareEdit(HWND edit) {
    if (!edit) return;
    const auto styles = GetWindowLongPtrW(edit, GWL_EXSTYLE);
    if (styles & WS_EX_CLIENTEDGE) {
        SetWindowLongPtrW(edit, GWL_EXSTYLE, styles & ~static_cast<LONG_PTR>(WS_EX_CLIENTEDGE));
        SetWindowPos(edit, nullptr, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    SetWindowSubclass(edit, licenseEdit, editSubclass, 0);
}

void heading(Canvas& canvas, wchar_t symbol, std::wstring_view title, std::wstring_view subtitle) {
    canvas.glyph({25, 15, 56, 53}, symbol, 45);
    canvas.text({97, 15, 375, 29}, title, 22, Theme::text, true, singleLine);
    canvas.text({98, 46, 369, 38}, subtitle, 14, Theme::text, false, paragraph);
}

void drawWelcome(Canvas& canvas, const Wizard& state) {
    canvas.aurora({0, 0, 229, pageHeight}, {20, 70, 191, 199}, false);
    canvas.text({245, 29, 231, 65}, state.tr(L"Welcome to\nImGui Studio", L"Bienvenido a\nImGui Studio"),
                27, Theme::text, true, paragraph);
    canvas.text({247, 99, 220, 24}, state.tr(L"Setup Wizard", L"Asistente de instalación"), 20, RGB(199, 195, 247), true);
    std::wstring install{state.tr(L"This will install ImGui Studio ", L"Se instalará ImGui Studio ")};
    install += state.version;
    install += state.tr(L" on your computer.", L" en tu equipo.");
    canvas.text({247, 145, 220, 49}, install, 15, Theme::text, false, paragraph);
    canvas.text({247, 200, 221, 84},
        state.tr(L"A visual designer and development environment for Dear ImGui.",
                 L"Diseñador visual y entorno de desarrollo para Dear ImGui."), 15, Theme::text, false, paragraph);
    std::wstring badge{state.tr(L"Version ", L"Versión ")};
    badge += state.version;
    canvas.badge({247, 285, 135, 32}, badge);
    canvas.glyph({247, 328, 25, 25}, iconScreen, 20, Theme::muted);
    canvas.text({283, 328, 150, 25}, L"Windows", 13, Theme::muted);
}

void drawLicense(Canvas& canvas, const Wizard& state) {
    heading(canvas, iconFileText, state.tr(L"License Agreement", L"Acuerdo de licencia"),
            state.tr(L"Please read the following license agreement carefully.",
                     L"Lee atentamente el siguiente acuerdo de licencia."));
    canvas.panel({22, 84, 452, 166}, 10, Theme::field, RGB(16, 21, 36), Theme::outline);
    const auto scroll = licenseScroll(item(state.page, firstCustom + 1));
    canvas.panel(licenseTrack, 3, RGB(35, 43, 70), RGB(30, 36, 59), CLR_INVALID);
    const int offset = scroll.maximum ? std::clamp(scroll.current, 0, scroll.maximum) * (licenseTrack.h - scroll.thumb) / scroll.maximum : 0;
    canvas.panel({licenseTrack.x, licenseTrack.y + offset, licenseTrack.w, scroll.thumb},
                 3, RGB(104, 112, 158), RGB(72, 81, 126), CLR_INVALID);
    canvas.glyph({28, 301, 25, 25}, iconDiagnosticInfo, 22);
    canvas.text({63, 299, 376, 23}, state.tr(L"Third-party licenses", L"Licencias de terceros"), 14, Theme::text, true);
}

void drawComponents(Canvas& canvas, const Wizard& state) {
    heading(canvas, iconLayers, state.tr(L"Select Components", L"Seleccionar componentes"),
            state.tr(L"Choose the components you want to install.", L"Elige los componentes que quieras instalar."));
    canvas.panel({22, 78, 452, 236}, 10, Theme::field, Theme::field, Theme::outline);
    canvas.glyph({40, 92, 42, 36}, iconLibraryFile, 32);
    canvas.text({106, 87, 336, 23}, state.tr(L"ImGui Studio (required)", L"ImGui Studio (obligatorio)"), 16, Theme::text, true);
    canvas.text({106, 110, 336, 20}, state.tr(L"Core application, Designer, IDE and Marketplace",
                L"Aplicación principal, Diseñador, IDE y Marketplace"), 13, Theme::text);
    const auto sizeText = [](int kib) {
        return kib < 1024 ? std::to_wstring(kib) + L" KiB" : std::to_wstring((kib + 1023) / 1024) + L" MiB";
    };
    canvas.text({367, 87, 90, 22}, sizeText(state.coreKiB), 12, Theme::text, false,
                DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    canvas.text({367, 166, 90, 21}, sizeText(state.sampleKiB), 12, Theme::muted, false,
                DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    canvas.panel({34, 133, 428, 1}, 0, Theme::outline, Theme::outline, CLR_INVALID);
    const std::array<std::wstring_view, 3> descriptions{
        state.tr(L"Examples for projects and widgets", L"Ejemplos de proyectos y widgets"),
        state.tr(L"Create a shortcut on the desktop", L"Crea un acceso directo en el escritorio"),
        state.tr(L"Add ImGui Studio to the Start Menu", L"Añade ImGui Studio al menú Inicio")};
    for (int i = 0; i < 3; ++i) {
        const auto index = static_cast<size_t>(i);
        canvas.text({106, 165 + i * 51, 348, 21}, descriptions[index], 13, Theme::muted);
    }
    canvas.glyph({27, 326, 25, 25}, iconDiagnosticInfo, 20);
    const auto size = label(item(state.page, firstCustom + 4));
    canvas.text({63, 324, 400, 24}, size, 15, Theme::text, true);
    canvas.text({63, 348, 400, 17}, state.tr(L"The size is estimated and may vary.",
                L"El tamaño es aproximado y puede variar."), 12, Theme::muted);
}

void drawLocation(Canvas& canvas, const Wizard& state) {
    heading(canvas, iconFolder, state.tr(L"Installation Location", L"Ubicación de instalación"),
            state.tr(L"Choose where to install ImGui Studio.", L"Elige dónde instalar ImGui Studio."));
    canvas.panel({33, 98, 430, 43}, 8, RGB(27, 33, 58), Theme::field, Theme::outline);
    canvas.glyph({40, 157, 27, 27}, iconLibraryFile, 25);
    canvas.text({81, 155, 380, 30}, label(item(state.page, nativeRequired)), 14);
    const auto free = label(item(state.page, nativeAvailable));
    if (!free.empty()) {
        const bool enough = IsWindowEnabled(item(state.host, IDOK));
        canvas.glyph({40, 191, 27, 27}, enough ? iconCheck : iconDiagnosticAlert, 22,
                     enough ? Theme::success : RGB(252, 173, 84));
        canvas.text({81, 190, 380, 30}, free, 14);
    }
    canvas.panel({46, 246, 21, 21}, 11, RGB(143, 83, 255), RGB(110, 59, 235), CLR_INVALID);
    canvas.panel({54, 254, 5, 5}, 3, Theme::text, Theme::text, CLR_INVALID);
    canvas.text({81, 243, 380, 28}, state.tr(L"Install for all users (administrator access required)",
                L"Instalar para todos los usuarios (requiere permisos de administrador)"), 13, Theme::text,
                false, singleLine);
}

void drawProgress(Canvas& canvas, const Wizard& state) {
    heading(canvas, iconDownload, state.tr(L"Installing ImGui Studio", L"Instalando ImGui Studio"),
            state.tr(L"Please wait while Setup installs ImGui Studio on your computer.",
                     L"Espera mientras el asistente instala ImGui Studio en tu equipo."));
    int percent{};
    std::wstring status;
    progressValues(percent, status);
    const bool details = IsWindowVisible(item(state.page, nativeList));
    if (!details) canvas.aurora({18, 92, 460, 185}, {166, 97, 163, 146}, true);
    canvas.text({27, 278, 425, 23}, state.tr(L"Installing components…", L"Instalando componentes…"),
                15, Theme::text, true);
    canvas.text({27, 307, 438, 20}, status, 14, Theme::text, false, singleLine);
    canvas.progress({28, 338, 380, 17}, percent);
    canvas.text({425, 331, 55, 30}, std::to_wstring(percent) + L"%", 14);
}

void drawFinish(Canvas& canvas, const Wizard& state) {
    canvas.aurora({0, 0, 180, pageHeight}, {12, 82, 156, 165}, false);
    canvas.readyBadge({readyBadge::left, readyBadge::top, readyBadge::size, readyBadge::size});
    canvas.text({242, 24, 249, 43}, state.tr(L"ImGui Studio is ready!", L"¡ImGui Studio está listo!"),
                21, Theme::text, true, singleLine);
    const auto result = label(item(state.page, firstCustom + 2));
    std::wstring_view lines{result};
    const auto nextLine = [&]() {
        const auto end = lines.find_first_of(L"\r\n");
        const auto line = lines.substr(0, end);
        const auto next = lines.find_first_not_of(L"\r\n", end);
        lines = next == std::wstring_view::npos ? std::wstring_view{} : lines.substr(next);
        return line;
    };
    canvas.text({192, 77, 293, 26}, nextLine(), 14, Theme::text, false, singleLine);
    canvas.text({192, 104, 293, 23}, nextLine(), 13, Theme::muted, false, singleLine);
    const auto completed = [&](int y, std::wstring_view message) {
        canvas.panel({196, y + 4, 18, 18}, 4, RGB(105, 226, 98), RGB(71, 187, 63), CLR_INVALID);
        canvas.glyph({196, y + 4, 18, 18}, iconCheck, 15, Theme::surface);
        canvas.text({232, y, 257, 24}, message, 13, Theme::text, false, singleLine);
    };
    completed(136, state.tr(L"Application installed successfully", L"Aplicación instalada correctamente"));
    completed(163, state.tr(L"Marketplace included", L"Marketplace incluido"));
    for (int y = 190; y < 261 && !lines.empty(); y += 24) completed(y, nextLine());
}

using PagePainter = void(*)(Canvas&, const Wizard&);
constexpr std::array<PagePainter, 6> painters{drawWelcome, drawLicense, drawComponents, drawLocation, drawProgress, drawFinish};

void movePages(Wizard& state) {
    RECT rect{};
    GetClientRect(state.host, &rect);
    const float full = dpiScale(state.host);
    state.scale = std::min({full, static_cast<float>(rect.right) / width, static_cast<float>(rect.bottom) / height});
    if (state.scale <= 0) return;
    const auto px = [scale = state.scale](int value) { return static_cast<int>(std::lround(static_cast<float>(value) * scale)); };
    const int x = (rect.right - px(width)) / 2;
    const int y = (rect.bottom - px(height)) / 2;
    state.root = {x, y, x + px(width), y + px(height)};
    state.content = {x, y + px(captionHeight), x + px(width), y + px(captionHeight + pageHeight)};

    for (auto child = GetWindow(state.host, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        const auto id = GetDlgCtrlID(child);
        if (child != state.page && id >= 1000) ShowWindow(child, SW_HIDE);
    }
    const bool welcome = state.screen == Page::Welcome;
    const bool finish = state.screen == Page::Finish;
    const bool progress = state.screen == Page::Progress;
    if (welcome) {
        button(state.host, IDCANCEL, {245, footerY, 106, 42}, ButtonRole::Secondary, x, y);
        button(state.host, IDOK, {365, footerY, 112, 42}, ButtonRole::Primary, x, y);
        ShowWindow(item(state.host, back), SW_HIDE);
    } else if (finish || progress) {
        const int action = finish ? IDOK : IDCANCEL;
        button(state.host, action, {353, footerY, 121, 42},
               finish ? ButtonRole::Primary : ButtonRole::Secondary, x, y);
        ShowWindow(item(state.host, finish ? IDCANCEL : IDOK), SW_HIDE);
        ShowWindow(item(state.host, back), SW_HIDE);
    } else {
        button(state.host, back, {216, footerY, 121, 42}, ButtonRole::Secondary, x, y);
        button(state.host, IDOK, {353, footerY, 121, 42}, ButtonRole::Primary, x, y);
        ShowWindow(item(state.host, IDCANCEL), SW_HIDE);
    }
    if (!state.page) return;
    place(state.page, {1, captionHeight, width - 2, pageHeight}, state.scale, x, y);
    const auto move = [&](int id, Rect area) {
        place(item(state.page, id), area, state.scale);
    };
    switch (state.screen) {
    case Page::Welcome:
        hideChildrenExcept(state.page, {});
        break;
    case Page::License:
        hideChildrenExcept(state.page, {firstCustom + 1, firstCustom + 2, firstCustom + 3});
        move(firstCustom + 1, {38, 98, 416, 140});
        if (const auto edit = item(state.page, firstCustom + 1)) {
            prepareEdit(edit);
            ShowScrollBar(edit, SB_VERT, FALSE);
        }
        button(state.page, firstCustom + 2, {25, 260, 437, 29}, ButtonRole::Check);
        button(state.page, firstCustom + 3, {63, 324, 324, 25}, ButtonRole::LicenseLink);
        break;
    case Page::Components:
        hideChildrenExcept(state.page, {firstCustom + 1, firstCustom + 2, firstCustom + 3});
        // Center the visible labels in the row while keeping the native checkbox click area on the left.
        for (int i = 0; i < 3; ++i) button(state.page, firstCustom + 1 + i, {39, 137 + i * 51, 417, 29}, ButtonRole::Check);
        break;
    case Page::Location:
        hideChildrenExcept(state.page, {nativePath, nativeBrowse});
        move(nativePath, {47, 109, 352, 25});
        prepareEdit(item(state.page, nativePath));
        button(state.page, nativeBrowse, {409, 98, 54, 43}, ButtonRole::Browse);
        break;
    case Page::Progress:
        hideChildrenExcept(state.page, {nativeDetails, nativeList});
        move(nativeList, {27, 93, 441, 181});
        if (IsWindowVisible(item(state.page, nativeDetails)))
            button(state.page, nativeDetails, {365, 67, 118, 23}, ButtonRole::LicenseLink);
        break;
    case Page::Finish:
        hideChildrenExcept(state.page, {firstCustom + 3, firstCustom + 4});
        button(state.page, firstCustom + 3, {190, 275, 290, 30}, ButtonRole::Check);
        move(firstCustom + 4, {194, 308, 283, 30});
        break;
    }
    InvalidateRect(state.host, nullptr, FALSE);
    InvalidateRect(state.page, nullptr, FALSE);
}

std::array<Rect, 3> captionButtons() {
    return {{{362, 0, 44, captionHeight}, {406, 0, 44, captionHeight}, {450, 0, 44, captionHeight}}};
}

int captionHit(const Wizard& state, POINT point) {
    if (point.y < state.root.top || point.y >= state.content.top) return -1;
    const auto x = logicalSize(point.x - state.root.left, state.scale);
    const auto actions = captionButtons();
    for (int i = 0; i < 3; ++i)
        if (x >= actions[static_cast<size_t>(i)].x && x < actions[static_cast<size_t>(i)].x + 44) return i;
    return -1;
}

void paintHost(HWND window, HDC dc, const Wizard& state) {
    Canvas canvas(window, dc, state.artwork, state.scale, state.root.left, state.root.top);
    canvas.surface(Theme::surface);
    canvas.panel({1, 1, width - 2, height - 2}, 13, Theme::surface, RGB(11, 15, 28), Theme::outline);
    canvas.panel({1, 1, width - 2, captionHeight + 7}, 12, RGB(28, 33, 59), RGB(19, 24, 43), CLR_INVALID);
    canvas.systemIcon(state.host, {14, 8, 22, 22});
    canvas.text({49, 0, 280, captionHeight}, L"ImGui Studio Setup", 15, Theme::text, true);
    constexpr std::array<wchar_t, 3> icons{iconMinimize, iconMaximize, iconClose};
    const auto buttons = captionButtons();
    for (int i = 0; i < 3; ++i) {
        const auto index = static_cast<size_t>(i);
        const Rect box = buttons[index];
        if (state.hoverCaption == i || state.pressedCaption == i) {
            const auto fill = i == 2 ? RGB(139, 38, 64) : RGB(49, 57, 89);
            canvas.panel({box.x + 2, 3, box.w - 4, box.h - 6}, 7, fill, fill, CLR_INVALID);
        }
        canvas.glyph(box, i == 1 && IsZoomed(state.host) ? iconRestore : icons[index], 17, Theme::text);
    }
}

LRESULT CALLBACK contentProc(HWND window, UINT message, WPARAM key, LPARAM param, UINT_PTR id, DWORD_PTR) {
    if (!wizard) return DefSubclassProc(window, message, key, param);
    switch (message) {
    case WM_NCDESTROY:
        RemoveWindowSubclass(window, contentProc, id);
        if (wizard->page == window) wizard->page = nullptr;
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(window, &paint);
        {
            Canvas canvas(window, dc, wizard->artwork, wizard->scale);
            canvas.surface(Theme::surface);
            painters[static_cast<size_t>(wizard->screen)](canvas, *wizard);
        }
        EndPaint(window, &paint);
        return 0;
    }
    case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT: {
        const auto control = reinterpret_cast<HWND>(param);
        const int controlId = GetDlgCtrlID(control);
        const bool edit = controlId == nativePath || (wizard->screen == Page::License && controlId == firstCustom + 1);
        const auto dc = reinterpret_cast<HDC>(key);
        SetTextColor(dc, Theme::text);
        SetBkColor(dc, edit ? Theme::field : Theme::surface);
        return reinterpret_cast<LRESULT>(edit ? wizard->fieldBrush : wizard->bodyBrush);
    }
    case WM_COMMAND:
        InvalidateRect(window, nullptr, FALSE);
        break;
    case WM_LBUTTONDOWN: case WM_MOUSEMOVE:
        if (wizard->screen == Page::License) {
            const auto x = logicalSize(GET_X_LPARAM(param), wizard->scale);
            const auto y = logicalSize(GET_Y_LPARAM(param), wizard->scale);
            if (message == WM_LBUTTONDOWN && x >= licenseTrack.x - 4 && x <= licenseTrack.x + 11 &&
                y >= licenseTrack.y && y <= licenseTrack.y + licenseTrack.h) {
                wizard->draggingLicense = true;
                SetCapture(window);
            }
            if (wizard->draggingLicense) {
                const auto edit = item(window, firstCustom + 1);
                const auto range = licenseScroll(edit);
                const int travel = std::max(1, licenseTrack.h - range.thumb);
                const int target = std::clamp(y - licenseTrack.y - range.thumb / 2, 0, travel) * range.maximum / travel;
                SendMessageW(edit, EM_LINESCROLL, 0, target - range.current);
                return 0;
            }
        }
        break;
    case WM_LBUTTONUP: case WM_CAPTURECHANGED:
        if (wizard->draggingLicense) {
            wizard->draggingLicense = false;
            if (GetCapture() == window) ReleaseCapture();
            return 0;
        }
        break;
    default:
        break;
    }
    return DefSubclassProc(window, message, key, param);
}

void roundWindow(HWND window) {
    if (!wizard) return;
    if (IsZoomed(window)) {
        SetWindowRgn(window, nullptr, TRUE);
        return;
    }
    RECT size{};
    GetWindowRect(window, &size);
    const auto radius = static_cast<int>(std::lround(26 * dpiScale(window)));
    const auto region = CreateRoundRectRgn(0, 0, size.right - size.left, size.bottom - size.top, radius, radius);
    if (region && !SetWindowRgn(window, region, TRUE)) DeleteObject(region);
}

LRESULT CALLBACK hostProc(HWND window, UINT message, WPARAM key, LPARAM param, UINT_PTR id, DWORD_PTR) {
    if (!wizard) return DefSubclassProc(window, message, key, param);
    switch (message) {
    case WM_NCDESTROY: {
        KillTimer(window, progressTimer);
        RemoveWindowSubclass(window, hostProc, id);
        const auto result = DefSubclassProc(window, message, key, param);
        wizard.reset();
        return result;
    }
    case WM_NCCALCSIZE:
        return 0;
    case WM_NCHITTEST: {
        POINT pointer{GET_X_LPARAM(param), GET_Y_LPARAM(param)};
        ScreenToClient(window, &pointer);
        if (pointer.y >= wizard->root.top && pointer.y < wizard->content.top &&
            captionHit(*wizard, pointer) < 0) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(window, &paint);
        paintHost(window, dc, *wizard);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_DPICHANGED: {
        const auto box = reinterpret_cast<const RECT*>(param);
        const float scale = static_cast<float>(LOWORD(key)) / 96;
        SetWindowPos(window, nullptr, box->left, box->top, static_cast<int>(width * scale), static_cast<int>(height * scale),
                     SWP_NOZORDER | SWP_NOACTIVATE);
        PostMessageW(window, refreshLayout, 0, 0);
        break;
    }
    case WM_SIZE:
        if (key != SIZE_MINIMIZED) PostMessageW(window, refreshLayout, 0, 0);
        break;
    case refreshLayout:
        movePages(*wizard);
        roundWindow(window);
        return 0;
    case WM_TIMER:
        if (key == progressTimer && wizard->page) InvalidateRect(wizard->page, nullptr, FALSE);
        break;
    case WM_MOUSEMOVE: {
        POINT pointer{GET_X_LPARAM(param), GET_Y_LPARAM(param)};
        const auto target = captionHit(*wizard, pointer);
        if (target != wizard->hoverCaption) {
            wizard->hoverCaption = target;
            InvalidateRect(window, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, window, 0};
        TrackMouseEvent(&tracking);
        break;
    }
    case WM_MOUSELEAVE:
        wizard->hoverCaption = -1;
        InvalidateRect(window, nullptr, FALSE);
        break;
    case WM_LBUTTONDOWN:
        wizard->pressedCaption = captionHit(*wizard, {GET_X_LPARAM(param), GET_Y_LPARAM(param)});
        if (wizard->pressedCaption >= 0) {
            SetCapture(window);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        break;
    case WM_LBUTTONUP: {
        const auto action = wizard->pressedCaption;
        if (action >= 0) {
            wizard->pressedCaption = -1;
            ReleaseCapture();
            if (action == captionHit(*wizard, {GET_X_LPARAM(param), GET_Y_LPARAM(param)})) {
                const auto command = action == 0 ? SC_MINIMIZE : action == 1 ? (IsZoomed(window) ? SC_RESTORE : SC_MAXIMIZE) : SC_CLOSE;
                PostMessageW(window, WM_SYSCOMMAND, command, 0);
            }
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        break;
    }
    default:
        break;
    }
    return DefSubclassProc(window, message, key, param);
}
}

extern "C" int WINAPI StudioSetupInitialize(HWND window, const wchar_t* directory, const wchar_t* version, int language) noexcept {
    try {
        HIGHCONTRASTW contrast{sizeof(contrast)};
        if (!window || !directory || !version ||
            (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
             (contrast.dwFlags & HCF_HIGHCONTRASTON))) return 0;
        HMODULE module{};
        const auto flags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN;
        // NSIS System may free its reference after calling this export. The window callbacks
        // must remain resident until the installer process exits.
        if (!GetModuleHandleExW(flags, reinterpret_cast<LPCWSTR>(&StudioSetupInitialize), &module)) return 0;
        auto implementation = std::make_unique<Wizard>(window, directory, version, PRIMARYLANGID(language) == LANG_SPANISH);
        if (!implementation->artwork.token || !SetWindowSubclass(window, hostProc, hostSubclass, 0)) return 0;
        wizard = std::move(implementation);
        auto styles = GetWindowLongPtrW(window, GWL_STYLE);
        styles &= ~static_cast<LONG_PTR>(WS_CAPTION);
        styles |= WS_CLIPCHILDREN | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU;
        SetWindowLongPtrW(window, GWL_STYLE, styles);

        RECT original{};
        GetWindowRect(window, &original);
        const auto scale = dpiScale(window);
        const auto w = static_cast<int>(std::lround(width * scale));
        const auto h = static_cast<int>(std::lround(height * scale));
        const int x = original.left + ((original.right - original.left) - w) / 2;
        const int y = original.top + ((original.bottom - original.top) - h) / 2;
        SetWindowPos(window, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        roundWindow(window);
        return 1;
    } catch (...) {
        return 0;
    }
}

extern "C" void WINAPI StudioSetupPage(HWND page, int screen, int coreKiB, int sampleKiB) noexcept {
    if (!wizard || !page || screen < 0 || screen >= static_cast<int>(painters.size())) return;
    wizard->page = page;
    wizard->screen = static_cast<Page>(screen);
    wizard->coreKiB = coreKiB;
    wizard->sampleKiB = sampleKiB;
    if (wizard->screen == Page::License) {
        try { reflowLicense(item(page, firstCustom + 1)); } catch (...) {}
    }
    SetWindowLongPtrW(page, GWL_STYLE, GetWindowLongPtrW(page, GWL_STYLE) | WS_CLIPCHILDREN);
    SetWindowSubclass(page, contentProc, pageSubclass, 0);
    movePages(*wizard);
    KillTimer(wizard->host, progressTimer);
    if (wizard->screen == Page::Progress) SetTimer(wizard->host, progressTimer, 34, nullptr);
    PostMessageW(wizard->host, refreshLayout, 0, 0);
}

}

