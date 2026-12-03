
// ==WindhawkMod==
// @id              custom-desktop-watermark-fork-fork2
// @name            Custom Desktop Watermark - Center Right
// @description     Customizable desktop watermark with adjustable font size
// @version         1.4.0
// @author          aubymori
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lgdi32 -DWINVER=0x0A00
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Custom Desktop Watermark - Center Right

Custom text displayed vertically centered near the right edge
of the desktop. Supports adjustable font size, bold text,
alignment, and classic font selection.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- lines:
  - - text: ""
      $name: Text
    - title: false
      $name: Use caption font
      $description: Use caption font instead of message font when classic fonts are enabled.
    - bold: false
      $name: Bold text
      $description: Force this line to use bold text always.
    - align: right
      $name: Align
      $description: The edge to align the line of text to.
      $options:
        - left: Left
        - center: Center
        - right: Right
  $name: Text lines
- fontSize: 16
  $name: Font size
  $description: Font size in points.
- classic: false
  $name: Use classic fonts
  $description: Use caption/message fonts instead of caption fonts.
*/
// ==/WindhawkModSettings==

#include <windhawk_utils.h>
#include <vector>
#include <string>

#define RECTWIDTH(rc)  ((rc).right - (rc).left)
#define RECTHEIGHT(rc) ((rc).bottom - (rc).top)

WINUSERAPI BOOL WINAPI SystemParametersInfoForDpi(
    UINT uiAction,
    UINT uiParam,
    PVOID pvParam,
    UINT fWinIni,
    UINT dpi
);

struct WatermarkLine
{
    std::wstring text;
    bool title;
    bool bold;
    int align;
};

std::vector<WatermarkLine> g_lines;
bool g_fClassic = false;
int g_fontSize = 16;

bool (*CDesktopWatermark_s_WantWatermark_orig)(void);

bool CDesktopWatermark_s_WantWatermark_hook(void)
{
    return true;
}

int CalculateTextWidth(HDC hdc, LPCWSTR text)
{
    RECT rc = {};

    DrawTextW(
        hdc, text, -1,
        &rc, DT_CALCRECT | DT_SINGLELINE
    );

    return RECTWIDTH(rc);
}

int CalculateTextHeight(HDC hdc, LPCWSTR text)
{
    RECT rc = {};

    DrawTextW(
        hdc, text, -1,
        &rc, DT_CALCRECT | DT_SINGLELINE
    );

    return RECTHEIGHT(rc);
}

int PaintLine(
    HDC hdc,
    LPCRECT bounds,
    LPCWSTR text,
    HFONT font,
    int align,
    int width,
    int top
)
{
    HFONT oldFont = (HFONT)SelectObject(hdc, font);

    int height = CalculateTextHeight(hdc, text);

    RECT rc = {};
    rc.left = bounds->right - width;
    rc.right = bounds->right;
    rc.top = top;
    rc.bottom = top + height;

    int rightPadding = MulDiv(
        8, GetDeviceCaps(hdc, LOGPIXELSX), 96
    );

    OffsetRect(&rc, -rightPadding, 0);

    DrawTextW(
        hdc, text, -1,
        &rc, DT_SINGLELINE | align
    );

    SelectObject(hdc, oldFont);

    return height;
}

void (*CDesktopWatermark_s_DesktopBuildPaint_orig)(
    HDC, LPCRECT, HFONT
);

void CDesktopWatermark_s_DesktopBuildPaint_hook(
    HDC hdc,
    LPCRECT bounds,
    HFONT
)
{
    COLORREF oldColor = SetTextColor(
        hdc, RGB(255, 255, 255)
    );
    SetTextColor(hdc, RGB(255, 255, 255));

    int oldBkMode = SetBkMode(hdc, TRANSPARENT);

    NONCLIENTMETRICSW ncm = { sizeof(ncm) };
    int dpi = GetDeviceCaps(hdc, LOGPIXELSX);

    using SpiForDpi = decltype(&SystemParametersInfoForDpi);

    static SpiForDpi spi = (SpiForDpi)GetProcAddress(
        GetModuleHandleW(L"user32.dll"),
        "SystemParametersInfoForDpi"
    );

    if (spi)
    {
        spi(
            SPI_GETNONCLIENTMETRICS,
            sizeof(ncm),
            &ncm,
            0,
            dpi
        );
    }
    else
    {
        SystemParametersInfoW(
            SPI_GETNONCLIENTMETRICS,
            sizeof(ncm),
            &ncm,
            0
        );
    }

    // Apply the custom point size to both font families.
    int fontHeight = -MulDiv(g_fontSize, dpi, 72);

    ncm.lfCaptionFont.lfHeight = fontHeight;
    ncm.lfMessageFont.lfHeight = fontHeight;

    HFONT titleFont =
        CreateFontIndirectW(&ncm.lfCaptionFont);

    HFONT messageFont =
        CreateFontIndirectW(&ncm.lfMessageFont);

    ncm.lfCaptionFont.lfWeight = FW_BOLD;
    ncm.lfMessageFont.lfWeight = FW_BOLD;

    HFONT titleBoldFont =
        CreateFontIndirectW(&ncm.lfCaptionFont);

    HFONT messageBoldFont =
        CreateFontIndirectW(&ncm.lfMessageFont);

    if (!titleFont || !messageFont ||
        !titleBoldFont || !messageBoldFont)
    {
        if (titleFont) DeleteObject(titleFont);
        if (messageFont) DeleteObject(messageFont);
        if (titleBoldFont) DeleteObject(titleBoldFont);
        if (messageBoldFont) DeleteObject(messageBoldFont);

        SetBkMode(hdc, oldBkMode);
        SetTextColor(hdc, oldColor);
        return;
    }

    int spacing = MulDiv(3, dpi, 96);
    int totalHeight = 0;
    int maxWidth = 0;

    // Measure the complete text block.
    for (const WatermarkLine& line : g_lines)
    {
        bool useMessage = g_fClassic && !line.title;

        HFONT font = useMessage
            ? (line.bold ? messageBoldFont : messageFont)
            : (line.bold ? titleBoldFont : titleFont);

        HFONT oldFont = (HFONT)SelectObject(hdc, font);

        int width = CalculateTextWidth(
            hdc, line.text.c_str()
        );

        int height = CalculateTextHeight(
            hdc, line.text.c_str()
        );

        SelectObject(hdc, oldFont);

        if (width > maxWidth)
            maxWidth = width;

        totalHeight += height + spacing;
    }

    if (!g_lines.empty())
        totalHeight -= spacing;

    // Center the block vertically.
    int currentY = bounds->top +
        (RECTHEIGHT(*bounds) - totalHeight) / 2;

    // Draw lines in their configured order.
    for (const WatermarkLine& line : g_lines)
    {
        bool useMessage = g_fClassic && !line.title;

        HFONT font = useMessage
            ? (line.bold ? messageBoldFont : messageFont)
            : (line.bold ? titleBoldFont : titleFont);

        int height = PaintLine(
            hdc,
            bounds,
            line.text.c_str(),
            font,
            line.align,
            maxWidth,
            currentY
        );

        currentY += height + spacing;
    }

    DeleteObject(titleFont);
    DeleteObject(messageFont);
    DeleteObject(titleBoldFont);
    DeleteObject(messageBoldFont);

    SetBkMode(hdc, oldBkMode);
    SetTextColor(hdc, oldColor);
}

const WindhawkUtils::SYMBOL_HOOK shell32DllHooks[] =
{
    {
        {
            L"public: static bool __cdecl CDesktopWatermark::s_WantWatermark(void)",
            L"private: static bool __cdecl CDesktopWatermark::s_IsDrawVersionAlwaysSet(void)"
        },
        &CDesktopWatermark_s_WantWatermark_orig,
        CDesktopWatermark_s_WantWatermark_hook,
        false
    },
    {
        {
            L"private: static void __cdecl CDesktopWatermark::s_DesktopBuildPaint(struct HDC__ *,struct tagRECT const *,struct HFONT__ *)",
            L"private: static void __cdecl CDesktopWatermark::s_DesktopBuildPaint(struct HDC__ *,struct tagRECT const *,struct HFONT__ *,bool)"
        },
        &CDesktopWatermark_s_DesktopBuildPaint_orig,
        CDesktopWatermark_s_DesktopBuildPaint_hook,
        false
    }
};

void LoadSettings(void)
{
    g_lines.clear();

    g_fClassic = Wh_GetIntSetting(L"classic");

    g_fontSize = Wh_GetIntSetting(L"fontSize");

    // Prevent invalid or excessively large font sizes.
    if (g_fontSize < 6)
        g_fontSize = 6;

    if (g_fontSize > 96)
        g_fontSize = 96;

    for (int i = 0; ; i++)
    {
        LPCWSTR text = Wh_GetStringSetting(
            L"lines[%i].text", i
        );

        if (!*text)
        {
            Wh_FreeStringSetting(text);
            break;
        }

        bool title = Wh_GetIntSetting(
            L"lines[%i].title", i
        );

        bool bold = Wh_GetIntSetting(
            L"lines[%i].bold", i
        );

        int align = DT_RIGHT;

        LPCWSTR alignment = Wh_GetStringSetting(
            L"lines[%i].align", i
        );

        if (wcscmp(alignment, L"left") == 0)
            align = DT_LEFT;
        else if (wcscmp(alignment, L"center") == 0)
            align = DT_CENTER;

        Wh_FreeStringSetting(alignment);

        g_lines.push_back({
            text, title, bold, align
        });

        Wh_FreeStringSetting(text);
    }
}

BOOL Wh_ModInit(void)
{
    LoadSettings();

    HMODULE shell = LoadLibraryExW(
        L"shell32.dll",
        NULL,
        LOAD_LIBRARY_SEARCH_SYSTEM32
    );

    if (!shell)
    {
        Wh_Log(L"Failed to load shell32.dll");
        return FALSE;
    }

    if (!WindhawkUtils::HookSymbols(
        shell,
        shell32DllHooks,
        ARRAYSIZE(shell32DllHooks)
    ))
    {
        Wh_Log(
            L"Failed to hook one or more shell32.dll symbols"
        );
        return FALSE;
    }

    return TRUE;
}

#define FCIDM_REFRESH 0xA220

void RefreshDesktop(void)
{
    HWND hwnd = FindWindowW(L"Progman", nullptr);

    if (hwnd)
    {
        SendMessageW(
            hwnd,
            WM_COMMAND,
            FCIDM_REFRESH,
            0
        );
    }
}

void Wh_ModSettingsChanged(void)
{
    LoadSettings();
    RefreshDesktop();
}

void Wh_ModAfterInit(void)
{
    RefreshDesktop();
}

void Wh_ModUninit(void)
{
    RefreshDesktop();
}
