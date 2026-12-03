// ==WindhawkMod==
// @id              taskbar-quick-settings-menu
// @name            Taskbar Quick Settings Menu
// @description     Adds auto-hide, widgets, search box, task view, all-displays, alignment, position and primary display toggles plus Restart Explorer to the taskbar right-click menu
// @version         1.5
// @author          RYJASM
// @github          https://github.com/RYJASM
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lole32 -loleaut32 -lruntimeobject -lshell32
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Taskbar Quick Settings Menu
Adds quick settings to the menu shown when right-clicking an empty area of the
taskbar (the one that normally only contains *Task Manager* and *Taskbar
settings*):
* **Show/Hide** — submenu with checkbox toggles:
  * **Autohide the taskbar**
  * **Show taskbar on all displays**
  * **Show widgets** — the Widgets button.
  * **Show search box** — toggles between the search box and no search on the
    taskbar.
  * **Show task view** — the Task View button.
* **Taskbar alignment** — submenu to align the taskbar items to the left or
  center.
* **Taskbar position** — submenu to move the taskbar to the top, right, bottom
  or left edge of the screen. Only works on Windows builds that support taskbar
  positions natively.
* **Primary display** — submenu to make another display the main display. Only
  shown when more than one display is connected in extended mode.
* **Restart Explorer** — restarts the shell.
Each entry can be turned off in the settings. The toggles reflect the current
state each time the menu opens, and change the setting the same way the Settings
app does, so changes are persisted by Windows.
**Only the Windows 11 XAML taskbar is supported.** The menu is a XAML
`MenuFlyout` created by `ContextMenus::ShowTaskbarSettingsContextMenu` in
`Taskbar.View.dll`; the mod hooks that function and adds the entries to the
flyout right after it opens. The widgets, search, task view, all-displays,
alignment and position entries use the `WindowsUdk.UI.Shell.TaskbarSettings` object implemented in
`Taskbar.dll`. The primary display entry uses `SetDisplayConfig`, like the
Display settings page.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- position: top
  $name: Position
  $options:
  - top: Top of the menu
  - bottom: Bottom of the menu
- separator: true
  $name: Add separator
  $description: Separate the entries from the built-in items
- allDisplaysItem: true
  $name: Show taskbar on all displays toggle
- widgetsItem: true
  $name: Show widgets toggle
- searchItem: true
  $name: Show search box toggle
- taskViewItem: true
  $name: Show task view toggle
- alignmentMenu: true
  $name: Taskbar alignment submenu
  $description: Add a submenu to align the taskbar items to the left or center
- positionMenu: true
  $name: Taskbar position submenu
  $description: Add a submenu to move the taskbar to the top, right, bottom or left
- primaryDisplayMenu: true
  $name: Primary display submenu
  $description: Add a submenu to choose the main display, shown when more than one display is connected in extended mode
- restartExplorerItem: true
  $name: Restart Explorer item
*/
// ==/WindhawkModSettings==

#include <windhawk_utils.h>

#include <shellapi.h>

#include <winrt/base.h>

#undef GetCurrentTime

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

using namespace winrt::Windows::UI::Xaml;
using winrt::Windows::Foundation::Collections::IVector;

namespace {

// Tag used to recognize our own items in the flyout.
constexpr wchar_t kItemTag[] = L"windhawk-taskbar-autohide-menu-toggle";

// Segoe Fluent Icons glyphs.
constexpr wchar_t kCheckboxGlyph[] = L"\uE739";         // Checkbox
constexpr wchar_t kCheckedCheckboxGlyph[] = L"\uE73A";  // CheckboxComposite
constexpr wchar_t kCheckMarkGlyph[] = L"\uE73E";        // CheckMark
constexpr wchar_t kTaskbarGlyph[] = L"\uE90E";  // Window with bottom bar
constexpr wchar_t kRefreshGlyph[] = L"\uE72C";  // Refresh
constexpr wchar_t kViewGlyph[] = L"\uE890";     // View
constexpr wchar_t kAlignGlyph[] = L"\uE8E4";    // AlignLeft
constexpr wchar_t kDisplayGlyph[] = L"\uE7F4";  // TVMonitor

// The built-in items' icons are 16px. Smaller icons are padded back out to
// 16px so the icon column (a Viewbox) doesn't scale them up again.
constexpr double kIconSize = 16;
constexpr double kCheckIconFontSize = 14;

// WindowsUdk.UI.Shell.TaskbarSettings, implemented in Taskbar.dll. Its setters
// are what the Settings app calls. They're looked up by symbol and called on
// the TaskbarSettings object passed to ShowTaskbarSettingsContextMenu.
enum TaskbarSettingsFunction {
    kGetLocation,
    kPutLocation,
    kGetShowDashboard,
    kPutShowDashboard,
    kGetShowTaskbarOnAllDisplays,
    kPutShowTaskbarOnAllDisplays,
    kGetSearchMode,
    kPutSearchMode,
    kGetShowTaskView,
    kPutShowTaskView,
    kGetAlignment,
    kPutAlignment,
    kTaskbarSettingsFunctionCount,
};

#define TASKBAR_SETTINGS_PRODUCE \
    L"@?$produce@UTaskbarSettings@implementation@Shell@UI@WindowsUdk@winrt@@UITaskbarSettings@3456@@impl@winrt@@"

constexpr PCWSTR kTaskbarSettingsSymbols[kTaskbarSettingsFunctionCount] = {
    L"?get_Location" TASKBAR_SETTINGS_PRODUCE L"UEAAHPEAH@Z",
    L"?put_Location" TASKBAR_SETTINGS_PRODUCE L"UEAAHH@Z",
    L"?get_ShowDashboard" TASKBAR_SETTINGS_PRODUCE L"UEAAHPEA_N@Z",
    L"?put_ShowDashboard" TASKBAR_SETTINGS_PRODUCE L"UEAAH_N@Z",
    L"?get_ShowTaskbarOnAllDisplays" TASKBAR_SETTINGS_PRODUCE L"UEAAHPEA_N@Z",
    L"?put_ShowTaskbarOnAllDisplays" TASKBAR_SETTINGS_PRODUCE L"UEAAH_N@Z",
    L"?get_SearchMode" TASKBAR_SETTINGS_PRODUCE L"UEAAHPEAH@Z",
    L"?put_SearchMode" TASKBAR_SETTINGS_PRODUCE L"UEAAHH@Z",
    L"?get_ShowTaskView" TASKBAR_SETTINGS_PRODUCE L"UEAAHPEA_N@Z",
    L"?put_ShowTaskView" TASKBAR_SETTINGS_PRODUCE L"UEAAH_N@Z",
    L"?get_Alignment" TASKBAR_SETTINGS_PRODUCE L"UEAAHPEAH@Z",
    L"?put_Alignment" TASKBAR_SETTINGS_PRODUCE L"UEAAHH@Z",
};

std::atomic<void*> g_taskbarSettingsFunctions[kTaskbarSettingsFunctionCount];
std::atomic<HANDLE> g_lookupThread;

// TaskbarSettings Location values match ABE_LEFT/TOP/RIGHT/BOTTOM.
struct TaskbarPosition {
    PCWSTR label;
    int location;
};

constexpr TaskbarPosition kTaskbarPositions[] = {
    {L"Top", ABE_TOP},
    {L"Right", ABE_RIGHT},
    {L"Bottom", ABE_BOTTOM},
    {L"Left", ABE_LEFT},
};

// TaskbarSettings Alignment values match the TaskbarAl registry value.
struct TaskbarAlignment {
    PCWSTR label;
    int alignment;
};

constexpr TaskbarAlignment kTaskbarAlignments[] = {
    {L"Left", 0},
    {L"Center", 1},
};

// TaskbarSettings SearchMode values match the SearchboxTaskbarMode registry
// value: 0 hidden, 1 icon only, 2 search box, 3 icon and label.
constexpr int kSearchModeHidden = 0;
constexpr int kSearchModeBox = 2;

struct Settings {
    bool atTop = true;
    bool separator = true;
    bool allDisplaysItem = true;
    bool widgetsItem = true;
    bool searchItem = true;
    bool taskViewItem = true;
    bool alignmentMenu = true;
    bool positionMenu = true;
    bool primaryDisplayMenu = true;
    bool restartExplorerItem = true;
};

std::mutex g_settingsMutex;
Settings g_settings;

std::atomic<bool> g_taskbarViewHooked;
std::atomic<bool> g_unloading;

Settings GetSettings() {
    std::lock_guard<std::mutex> lock(g_settingsMutex);
    return g_settings;
}

void LoadSettings() {
    Settings s;

    PCWSTR position = Wh_GetStringSetting(L"position");
    s.atTop = !position || wcscmp(position, L"bottom") != 0;
    Wh_FreeStringSetting(position);

    s.separator = Wh_GetIntSetting(L"separator");
    s.allDisplaysItem = Wh_GetIntSetting(L"allDisplaysItem");
    s.widgetsItem = Wh_GetIntSetting(L"widgetsItem");
    s.searchItem = Wh_GetIntSetting(L"searchItem");
    s.taskViewItem = Wh_GetIntSetting(L"taskViewItem");
    s.alignmentMenu = Wh_GetIntSetting(L"alignmentMenu");
    s.positionMenu = Wh_GetIntSetting(L"positionMenu");
    s.primaryDisplayMenu = Wh_GetIntSetting(L"primaryDisplayMenu");
    s.restartExplorerItem = Wh_GetIntSetting(L"restartExplorerItem");

    std::lock_guard<std::mutex> lock(g_settingsMutex);
    g_settings = std::move(s);
}

////////////////////////////////////////////////////////////////////////////////
// Actions

bool IsAutoHideEnabled() {
    APPBARDATA abd = {sizeof(abd)};
    return SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE;
}

DWORD WINAPI ToggleAutoHideThread(LPVOID) {
    APPBARDATA abd = {sizeof(abd)};
    abd.hWnd = FindWindow(L"Shell_TrayWnd", nullptr);

    UINT state = (UINT)SHAppBarMessage(ABM_GETSTATE, &abd);
    abd.lParam = state ^ ABS_AUTOHIDE;
    SHAppBarMessage(ABM_SETSTATE, &abd);

    Wh_Log(L"Auto-hide %s", (abd.lParam & ABS_AUTOHIDE) ? L"enabled"
                                                         : L"disabled");
    return 0;
}

// The auto-hide and display changes make the taskbar reposition itself. Make
// them from a worker thread so the XAML thread isn't blocked meanwhile.
void RunOnWorkerThread(LPTHREAD_START_ROUTINE routine, LPVOID param) {
    HANDLE thread = CreateThread(nullptr, 0, routine, param, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
    } else {
        routine(param);
    }
}

void RestartExplorer() {
    // This code runs inside explorer.exe, so the restart has to be done by
    // another process that outlives it.
    WCHAR systemDir[MAX_PATH];
    WCHAR windowsDir[MAX_PATH];
    if (!GetSystemDirectory(systemDir, ARRAYSIZE(systemDir)) ||
        !GetWindowsDirectory(windowsDir, ARRAYSIZE(windowsDir))) {
        return;
    }

    std::wstring cmd = std::wstring(systemDir) + L"\\cmd.exe";
    std::wstring commandLine = L"\"" + cmd +
                               L"\" /c taskkill /f /im explorer.exe & "
                               L"start \"\" \"" +
                               windowsDir + L"\\explorer.exe\"";

    STARTUPINFO si = {sizeof(si)};
    PROCESS_INFORMATION pi;
    if (CreateProcess(cmd.c_str(), commandLine.data(), nullptr, nullptr, FALSE,
                      CREATE_NO_WINDOW, nullptr, systemDir, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        Wh_Log(L"Failed to start restart command: %u", GetLastError());
    }
}

// A display in the desktop layout, i.e. a display configuration source.
// Displays duplicating each other share a source.
struct DisplaySourceId {
    LUID adapterId;
    UINT32 sourceId;
};

struct DisplaySource {
    DisplaySourceId id;
    std::wstring label;
    RECT rect;
    bool primary;
};

bool QueryActiveDisplayConfig(std::vector<DISPLAYCONFIG_PATH_INFO>& paths,
                              std::vector<DISPLAYCONFIG_MODE_INFO>& modes) {
    LONG result;
    do {
        UINT32 pathCount;
        UINT32 modeCount;
        result = GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount,
                                             &modeCount);
        if (result != ERROR_SUCCESS) {
            break;
        }

        paths.resize(pathCount);
        modes.resize(modeCount);
        result = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount,
                                    paths.data(), &modeCount, modes.data(),
                                    nullptr);
        paths.resize(pathCount);
        modes.resize(modeCount);
    } while (result == ERROR_INSUFFICIENT_BUFFER);

    if (result != ERROR_SUCCESS) {
        Wh_Log(L"QueryDisplayConfig failed: %ld", result);
        return false;
    }
    return true;
}

DISPLAYCONFIG_SOURCE_MODE* GetSourceMode(
    std::vector<DISPLAYCONFIG_MODE_INFO>& modes,
    const DISPLAYCONFIG_PATH_INFO& path) {
    UINT32 index = path.sourceInfo.modeInfoIdx;
    if (index >= modes.size() ||
        modes[index].infoType != DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE) {
        return nullptr;
    }
    return &modes[index].sourceMode;
}

bool IsPathOfSource(const DISPLAYCONFIG_PATH_INFO& path,
                    const DisplaySourceId& id) {
    return path.sourceInfo.adapterId.LowPart == id.adapterId.LowPart &&
           path.sourceInfo.adapterId.HighPart == id.adapterId.HighPart &&
           path.sourceInfo.id == id.sourceId;
}

std::wstring GetMonitorName(const DISPLAYCONFIG_PATH_INFO& path) {
    DISPLAYCONFIG_TARGET_DEVICE_NAME name = {};
    name.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
    name.header.size = sizeof(name);
    name.header.adapterId = path.targetInfo.adapterId;
    name.header.id = path.targetInfo.id;
    if (DisplayConfigGetDeviceInfo(&name.header) == ERROR_SUCCESS &&
        name.monitorFriendlyDeviceName[0]) {
        return name.monitorFriendlyDeviceName;
    }

    // Built-in panels often have no friendly name.
    switch (path.targetInfo.outputTechnology) {
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL:
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED:
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED:
            return L"Built-in display";
        default:
            return L"Display";
    }
}

std::vector<DisplaySource> GetDisplaySources() {
    std::vector<DisplaySource> sources;

    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    if (!QueryActiveDisplayConfig(paths, modes)) {
        return sources;
    }

    for (const auto& path : paths) {
        DISPLAYCONFIG_SOURCE_MODE* sourceMode = GetSourceMode(modes, path);
        if (!sourceMode) {
            continue;
        }

        DisplaySourceId id{path.sourceInfo.adapterId, path.sourceInfo.id};
        bool known = false;
        for (const auto& source : sources) {
            known = known || IsPathOfSource(path, source.id);
        }
        if (known) {
            continue;
        }

        POINTL position = sourceMode->position;

        // The primary display is the one at the origin of the desktop.
        sources.push_back({
            id,
            GetMonitorName(path) + L" (" +
                std::to_wstring(sourceMode->width) + L" × " +
                std::to_wstring(sourceMode->height),
            {position.x, position.y,
             position.x + (LONG)sourceMode->width,
             position.y + (LONG)sourceMode->height},
            position.x == 0 && position.y == 0,
        });
    }

    // List the displays in the order they're arranged in.
    std::sort(sources.begin(), sources.end(), [](const auto& a, const auto& b) {
        return a.rect.left != b.rect.left ? a.rect.left < b.rect.left
                                          : a.rect.top < b.rect.top;
    });

    // Identical monitors would get the same label, so tell them apart by
    // where they are relative to the primary display.
    const DisplaySource* primary = nullptr;
    for (const auto& source : sources) {
        if (source.primary) {
            primary = &source;
        }
    }

    std::vector<std::wstring> labels;
    for (const auto& source : sources) {
        std::wstring label = source.label;
        bool duplicate =
            std::count_if(sources.begin(), sources.end(), [&](const auto& s) {
                return s.label == source.label;
            }) > 1;
        if (duplicate && primary && !source.primary) {
            LONG dx = (source.rect.left + source.rect.right) -
                      (primary->rect.left + primary->rect.right);
            LONG dy = (source.rect.top + source.rect.bottom) -
                      (primary->rect.top + primary->rect.bottom);
            label += std::abs(dx) >= std::abs(dy)
                         ? (dx < 0 ? L", left" : L", right")
                         : (dy < 0 ? L", above" : L", below");
        }
        labels.push_back(label + L")");
    }

    for (size_t i = 0; i < sources.size(); i++) {
        sources[i].label = std::move(labels[i]);
    }

    return sources;
}

// Makes the display the primary one by moving the desktop origin to it, which
// is how the Display settings page does it.
DWORD WINAPI SetPrimaryDisplayThread(LPVOID param) {
    std::unique_ptr<DisplaySourceId> id((DisplaySourceId*)param);

    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    if (!QueryActiveDisplayConfig(paths, modes)) {
        return 0;
    }

    std::optional<POINTL> origin;
    for (const auto& path : paths) {
        DISPLAYCONFIG_SOURCE_MODE* sourceMode = GetSourceMode(modes, path);
        if (sourceMode && IsPathOfSource(path, *id)) {
            origin = sourceMode->position;
            break;
        }
    }

    if (!origin) {
        Wh_Log(L"Display no longer active");
        return 0;
    }

    for (auto& mode : modes) {
        if (mode.infoType == DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE) {
            mode.sourceMode.position.x -= origin->x;
            mode.sourceMode.position.y -= origin->y;
        }
    }

    LONG result = SetDisplayConfig(
        (UINT32)paths.size(), paths.data(), (UINT32)modes.size(), modes.data(),
        SDC_APPLY | SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_SAVE_TO_DATABASE |
            SDC_ALLOW_CHANGES);
    Wh_Log(L"SetDisplayConfig: %ld", result);
    return 0;
}

// Runs the action on the current (XAML) thread once the menu has finished
// handling the click and is closing.
void RunAfterMenuCloses(std::function<void()> action) {
    auto wrapped = [action = std::move(action)]() {
        if (!g_unloading) {
            action();
        }
    };

    auto queue = winrt::Windows::System::DispatcherQueue::GetForCurrentThread();
    if (!queue ||
        !queue.TryEnqueue(winrt::Windows::System::DispatcherQueuePriority::Low,
                          wrapped)) {
        wrapped();
    }
}

////////////////////////////////////////////////////////////////////////////////
// TaskbarSettings

// Enumerating a module's symbols can take a while the first time, so it's done
// on a worker thread once Taskbar.dll is loaded. Until it finishes, the entries
// that depend on it aren't shown.
DWORD WINAPI LookUpTaskbarSettingsFunctionsThread(LPVOID) {
    HMODULE module = GetModuleHandle(L"Taskbar.dll");
    if (!module) {
        Wh_Log(L"Taskbar.dll not loaded");
        return 0;
    }

    WH_FIND_SYMBOL_OPTIONS options = {sizeof(options)};
    options.noUndecoratedSymbols = TRUE;

    WH_FIND_SYMBOL symbol;
    HANDLE search = Wh_FindFirstSymbol(module, &options, &symbol);
    if (!search) {
        Wh_Log(L"Failed to enumerate Taskbar.dll symbols");
        return 0;
    }

    int remaining = kTaskbarSettingsFunctionCount;
    do {
        if (!symbol.symbolDecorated) {
            continue;
        }
        for (int i = 0; i < kTaskbarSettingsFunctionCount; i++) {
            if (!g_taskbarSettingsFunctions[i] &&
                wcscmp(symbol.symbolDecorated, kTaskbarSettingsSymbols[i]) ==
                    0) {
                g_taskbarSettingsFunctions[i] = symbol.address;
                remaining--;
                break;
            }
        }
    } while (remaining > 0 && Wh_FindNextSymbol(search, &symbol));

    Wh_FindCloseSymbol(search);

    for (int i = 0; i < kTaskbarSettingsFunctionCount; i++) {
        Wh_Log(L"%s: %p", kTaskbarSettingsSymbols[i],
               g_taskbarSettingsFunctions[i].load());
    }
    return 0;
}

void StartTaskbarSettingsFunctionsLookup() {
    if (g_lookupThread || !GetModuleHandle(L"Taskbar.dll")) {
        return;
    }

    HANDLE thread = CreateThread(nullptr, 0,
                                 LookUpTaskbarSettingsFunctionsThread, nullptr,
                                 0, nullptr);
    HANDLE expected = nullptr;
    if (thread && !g_lookupThread.compare_exchange_strong(expected, thread)) {
        // Another thread started the lookup at the same time.
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
}

// Returns true if the object's vtable contains the given function, i.e. it's
// the Taskbar.dll TaskbarSettings implementation we looked the function up in.
bool VtableContains(void* object, void* function) {
    void** vtable = *(void***)object;
    for (int i = 0; i < 64; i++) {
        if (vtable[i] == function) {
            return true;
        }
    }
    return false;
}

void* GetTaskbarSettingsFunction(
    const winrt::Windows::Foundation::IUnknown& taskbarSettings,
    TaskbarSettingsFunction function) {
    void* address = g_taskbarSettingsFunctions[function];
    if (!taskbarSettings || !address ||
        !VtableContains(winrt::get_abi(taskbarSettings), address)) {
        return nullptr;
    }
    return address;
}

bool HasTaskbarSetting(
    const winrt::Windows::Foundation::IUnknown& taskbarSettings,
    TaskbarSettingsFunction getter,
    TaskbarSettingsFunction setter) {
    return GetTaskbarSettingsFunction(taskbarSettings, getter) &&
           GetTaskbarSettingsFunction(taskbarSettings, setter);
}

template <typename T>
std::optional<T> GetTaskbarSetting(
    const winrt::Windows::Foundation::IUnknown& taskbarSettings,
    TaskbarSettingsFunction getter) {
    auto function = (HRESULT(WINAPI*)(void*, T*))GetTaskbarSettingsFunction(
        taskbarSettings, getter);
    if (!function) {
        return std::nullopt;
    }

    T value{};
    if (FAILED(function(winrt::get_abi(taskbarSettings), &value))) {
        return std::nullopt;
    }
    return value;
}

template <typename T>
void SetTaskbarSetting(
    const winrt::Windows::Foundation::IUnknown& taskbarSettings,
    TaskbarSettingsFunction setter,
    T value) {
    auto function = (HRESULT(WINAPI*)(void*, T))GetTaskbarSettingsFunction(
        taskbarSettings, setter);
    if (!function) {
        return;
    }

    HRESULT hr = function(winrt::get_abi(taskbarSettings), value);
    Wh_Log(L"%s(%d): 0x%08X", kTaskbarSettingsSymbols[setter], (int)value, hr);
}

////////////////////////////////////////////////////////////////////////////////
// Menu

bool IsOurItem(const Controls::MenuFlyoutItemBase& item) {
    auto tag = item.Tag().try_as<winrt::hstring>();
    return tag && *tag == kItemTag;
}

Controls::MenuFlyoutPresenter FindMenuFlyoutPresenter(
    const DependencyObject& root,
    int depth = 0) {
    if (!root) {
        return nullptr;
    }

    if (auto presenter = root.try_as<Controls::MenuFlyoutPresenter>()) {
        return presenter;
    }

    if (depth >= 4) {
        return nullptr;
    }

    int count = Media::VisualTreeHelper::GetChildrenCount(root);
    for (int i = 0; i < count; i++) {
        if (auto presenter = FindMenuFlyoutPresenter(
                Media::VisualTreeHelper::GetChild(root, i), depth + 1)) {
            return presenter;
        }
    }

    return nullptr;
}

Controls::FontIcon CreateGlyphIcon(PCWSTR glyph, double fontSize = kIconSize) {
    double padding = (kIconSize - fontSize) / 2;

    Controls::FontIcon icon;
    icon.Glyph(glyph);
    icon.FontSize(fontSize);
    icon.Margin({padding, padding, padding, padding});
    return icon;
}

Controls::MenuFlyoutItem CreateItem(PCWSTR text,
                                    Controls::IconElement icon,
                                    std::function<void()> onClick) {
    Controls::MenuFlyoutItem item;
    item.Text(text);
    item.Tag(winrt::box_value(kItemTag));
    if (icon) {
        item.Icon(icon);
    }
    item.Click([onClick = std::move(onClick)](
                   const winrt::Windows::Foundation::IInspectable&,
                   const RoutedEventArgs&) {
        if (!g_unloading) {
            onClick();
        }
    });
    return item;
}

// A ToggleMenuFlyoutItem would add a check column next to the icon column the
// built-in items already use, pushing the text out of line. Show the state as
// a checkbox glyph in the icon column instead.
Controls::MenuFlyoutItem CreateCheckboxItem(PCWSTR text,
                                            bool checked,
                                            std::function<void()> onClick) {
    return CreateItem(
        text,
        CreateGlyphIcon(checked ? kCheckedCheckboxGlyph : kCheckboxGlyph,
                        kCheckIconFontSize),
        std::move(onClick));
}

// A checkbox item for a boolean TaskbarSettings property, or nullptr if the
// property isn't available.
Controls::MenuFlyoutItem CreateTaskbarSettingCheckboxItem(
    PCWSTR text,
    const winrt::Windows::Foundation::IUnknown& taskbarSettings,
    TaskbarSettingsFunction getter,
    TaskbarSettingsFunction setter) {
    if (!HasTaskbarSetting(taskbarSettings, getter, setter)) {
        Wh_Log(L"%s not available", kTaskbarSettingsSymbols[setter]);
        return nullptr;
    }

    bool checked = GetTaskbarSetting<bool>(taskbarSettings, getter).value_or(
        false);

    return CreateCheckboxItem(text, checked, [=]() {
        RunAfterMenuCloses([=]() {
            SetTaskbarSetting<bool>(taskbarSettings, setter, !checked);
        });
    });
}

// Toggles between the search box and no search. Other modes (icon only, icon
// and label) show as unchecked, and checking switches them to the search box.
Controls::MenuFlyoutItem CreateSearchBoxItem(
    const winrt::Windows::Foundation::IUnknown& taskbarSettings) {
    if (!HasTaskbarSetting(taskbarSettings, kGetSearchMode, kPutSearchMode)) {
        Wh_Log(L"TaskbarSettings SearchMode not available");
        return nullptr;
    }

    bool checked = GetTaskbarSetting<int>(taskbarSettings, kGetSearchMode) ==
                   kSearchModeBox;

    return CreateCheckboxItem(L"Show search box", checked, [=]() {
        RunAfterMenuCloses([=]() {
            SetTaskbarSetting<int>(taskbarSettings, kPutSearchMode,
                                   checked ? kSearchModeHidden
                                           : kSearchModeBox);
        });
    });
}

Controls::MenuFlyoutSubItem CreateSubMenu(PCWSTR text, PCWSTR glyph) {
    Controls::MenuFlyoutSubItem subMenu;
    subMenu.Text(text);
    subMenu.Tag(winrt::box_value(kItemTag));
    subMenu.Icon(CreateGlyphIcon(glyph));
    return subMenu;
}

// An item of a pick-one submenu. The current choice is marked with a check
// mark and selecting it does nothing; selecting another one runs onSelect once
// the menu closes.
Controls::MenuFlyoutItem CreateRadioItem(PCWSTR text,
                                         bool isCurrent,
                                         std::function<void()> onSelect) {
    return CreateItem(
        text,
        isCurrent ? CreateGlyphIcon(kCheckMarkGlyph, kCheckIconFontSize)
                  : nullptr,
        [=, onSelect = std::move(onSelect)]() {
            if (!isCurrent) {
                RunAfterMenuCloses(onSelect);
            }
        });
}

// A submenu with one item per value of an int TaskbarSettings property, the
// current one marked with a check mark. Returns nullptr if the property isn't
// available.
template <typename Option, size_t N>
Controls::MenuFlyoutSubItem CreateTaskbarSettingRadioSubMenu(
    PCWSTR text,
    PCWSTR glyph,
    const Option (&options)[N],
    int Option::*valueMember,
    const winrt::Windows::Foundation::IUnknown& taskbarSettings,
    TaskbarSettingsFunction getter,
    TaskbarSettingsFunction setter) {
    if (!HasTaskbarSetting(taskbarSettings, getter, setter)) {
        Wh_Log(L"%s not available", kTaskbarSettingsSymbols[setter]);
        return nullptr;
    }

    auto subMenu = CreateSubMenu(text, glyph);

    std::optional<int> currentValue =
        GetTaskbarSetting<int>(taskbarSettings, getter);

    for (const auto& option : options) {
        int value = option.*valueMember;
        subMenu.Items().Append(
            CreateRadioItem(option.label, value == currentValue, [=]() {
                SetTaskbarSetting<int>(taskbarSettings, setter, value);
            }));
    }

    return subMenu;
}

// Only shown when the desktop spans more than one display; duplicated displays
// count as one.
Controls::MenuFlyoutSubItem CreatePrimaryDisplaySubMenu() {
    std::vector<DisplaySource> displays = GetDisplaySources();
    if (displays.size() < 2) {
        return nullptr;
    }

    auto subMenu = CreateSubMenu(L"Primary display", kDisplayGlyph);

    for (const auto& display : displays) {
        DisplaySourceId id = display.id;
        subMenu.Items().Append(
            CreateRadioItem(display.label.c_str(), display.primary, [=]() {
                RunOnWorkerThread(SetPrimaryDisplayThread,
                                  new DisplaySourceId(id));
            }));
    }

    return subMenu;
}

Controls::MenuFlyoutSubItem CreateAlignmentSubMenu(
    const winrt::Windows::Foundation::IUnknown& taskbarSettings) {
    return CreateTaskbarSettingRadioSubMenu(
        L"Taskbar alignment", kAlignGlyph, kTaskbarAlignments,
        &TaskbarAlignment::alignment, taskbarSettings, kGetAlignment,
        kPutAlignment);
}

Controls::MenuFlyoutSubItem CreatePositionSubMenu(
    const winrt::Windows::Foundation::IUnknown& taskbarSettings) {
    return CreateTaskbarSettingRadioSubMenu(
        L"Taskbar position", kTaskbarGlyph, kTaskbarPositions,
        &TaskbarPosition::location, taskbarSettings, kGetLocation,
        kPutLocation);
}

// Groups the checkbox toggles.
Controls::MenuFlyoutSubItem CreateShowHideSubMenu(
    const Settings& settings,
    const winrt::Windows::Foundation::IUnknown& taskbarSettings) {
    auto subMenu = CreateSubMenu(L"Show/Hide", kViewGlyph);

    auto add = [&](const Controls::MenuFlyoutItemBase& item) {
        if (item) {
            subMenu.Items().Append(item);
        }
    };

    add(CreateCheckboxItem(L"Autohide the taskbar", IsAutoHideEnabled(), []() {
        RunOnWorkerThread(ToggleAutoHideThread, nullptr);
    }));

    if (settings.allDisplaysItem) {
        add(CreateTaskbarSettingCheckboxItem(
            L"Show taskbar on all displays", taskbarSettings,
            kGetShowTaskbarOnAllDisplays, kPutShowTaskbarOnAllDisplays));
    }

    if (settings.widgetsItem) {
        add(CreateTaskbarSettingCheckboxItem(L"Show widgets", taskbarSettings,
                                             kGetShowDashboard,
                                             kPutShowDashboard));
    }

    if (settings.searchItem) {
        add(CreateSearchBoxItem(taskbarSettings));
    }

    if (settings.taskViewItem) {
        add(CreateTaskbarSettingCheckboxItem(L"Show task view", taskbarSettings,
                                             kGetShowTaskView,
                                             kPutShowTaskView));
    }

    return subMenu;
}

void InsertItems(const IVector<Controls::MenuFlyoutItemBase>& items,
                 const winrt::Windows::Foundation::IUnknown& taskbarSettings) {
    Settings settings = GetSettings();

    std::vector<Controls::MenuFlyoutItemBase> newItems;
    auto add = [&](const Controls::MenuFlyoutItemBase& item) {
        if (item) {
            newItems.push_back(item);
        }
    };

    add(CreateShowHideSubMenu(settings, taskbarSettings));

    if (settings.alignmentMenu) {
        add(CreateAlignmentSubMenu(taskbarSettings));
    }

    if (settings.positionMenu) {
        add(CreatePositionSubMenu(taskbarSettings));
    }

    if (settings.primaryDisplayMenu) {
        add(CreatePrimaryDisplaySubMenu());
    }

    Controls::MenuFlyoutItemBase restartItem{nullptr};
    if (settings.restartExplorerItem) {
        restartItem = CreateItem(L"Restart Explorer",
                                 CreateGlyphIcon(kRefreshGlyph),
                                 []() { RunAfterMenuCloses(RestartExplorer); });
    }

    // Restart Explorer goes next to the built-in Task Manager item, on the
    // other side of the separator from the toggles.
    Controls::MenuFlyoutSeparator separator{nullptr};
    if (settings.separator && items.Size() > 0) {
        separator = Controls::MenuFlyoutSeparator();
        separator.Tag(winrt::box_value(kItemTag));
    }

    if (settings.atTop) {
        add(separator);
        add(restartItem);
    } else {
        std::vector<Controls::MenuFlyoutItemBase> prefix;
        if (restartItem) {
            prefix.push_back(restartItem);
        }
        if (separator) {
            prefix.push_back(separator);
        }
        newItems.insert(newItems.begin(), prefix.begin(), prefix.end());
    }

    UINT index = settings.atTop ? 0 : items.Size();
    for (const auto& item : newItems) {
        items.InsertAt(index++, item);
    }
}

// Finds the open taskbar menu flyout and adds our items to it. Returns false
// if no suitable flyout is open yet.
bool AddItemsToOpenMenu(
    const FrameworkElement& element,
    const winrt::Windows::Foundation::IUnknown& taskbarSettings) {
    auto xamlRoot = element.XamlRoot();
    if (!xamlRoot) {
        Wh_Log(L"No XamlRoot");
        return false;
    }

    auto popups = Media::VisualTreeHelper::GetOpenPopupsForXamlRoot(xamlRoot);
    Wh_Log(L"%u open popup(s)", popups.Size());

    for (const auto& popup : popups) {
        auto presenter = FindMenuFlyoutPresenter(popup.Child());
        if (!presenter) {
            continue;
        }

        // MenuFlyout sets its Items collection as the presenter's ItemsSource,
        // so changes to it are reflected in the open menu.
        auto items =
            presenter.ItemsSource().try_as<IVector<Controls::MenuFlyoutItemBase>>();
        if (!items) {
            Wh_Log(L"MenuFlyoutPresenter without an items vector");
            continue;
        }

        for (const auto& item : items) {
            if (IsOurItem(item)) {
                Wh_Log(L"Already added");
                return true;
            }
        }

        InsertItems(items, taskbarSettings);
        Wh_Log(L"Added items (%u items now)", items.Size());
        return true;
    }

    return false;
}

////////////////////////////////////////////////////////////////////////////////
// Hooks

using ShowTaskbarSettingsContextMenu_t =
    void(WINAPI*)(const FrameworkElement& element,
                  void* taskbarSettings,
                  void* contextRequestedEventArgs,
                  unsigned __int64 param4);
ShowTaskbarSettingsContextMenu_t ShowTaskbarSettingsContextMenu_Original;

void WINAPI
ShowTaskbarSettingsContextMenu_Hook(const FrameworkElement& element,
                                    void* taskbarSettings,
                                    void* contextRequestedEventArgs,
                                    unsigned __int64 param4) {
    Wh_Log(L">");

    ShowTaskbarSettingsContextMenu_Original(element, taskbarSettings,
                                            contextRequestedEventArgs, param4);

    if (g_unloading) {
        return;
    }

    StartTaskbarSettingsFunctionsLookup();

    try {
        winrt::Windows::Foundation::IUnknown taskbarSettingsObject;
        if (taskbarSettings) {
            winrt::copy_from_abi(taskbarSettingsObject,
                                 *(void**)taskbarSettings);
        }

        if (AddItemsToOpenMenu(element, taskbarSettingsObject)) {
            return;
        }

        // The flyout wasn't open yet; try again once the current dispatch
        // completes, which is still before the menu is first rendered.
        Wh_Log(L"Menu flyout not found, retrying asynchronously");
        auto queue = winrt::Windows::System::DispatcherQueue::GetForCurrentThread();
        if (!queue) {
            return;
        }

        FrameworkElement elementCopy = element;
        queue.TryEnqueue(
            winrt::Windows::System::DispatcherQueuePriority::High,
            [elementCopy, taskbarSettingsObject]() {
                if (g_unloading) {
                    return;
                }
                try {
                    if (!AddItemsToOpenMenu(elementCopy,
                                            taskbarSettingsObject)) {
                        Wh_Log(L"Menu flyout still not found");
                    }
                } catch (const winrt::hresult_error& e) {
                    Wh_Log(L"Error 0x%08X: %s", e.code().value,
                           e.message().c_str());
                }
            });
    } catch (const winrt::hresult_error& e) {
        Wh_Log(L"Error 0x%08X: %s", e.code().value, e.message().c_str());
    }
}

bool HookTaskbarViewSymbols(HMODULE module) {
    WindhawkUtils::SYMBOL_HOOK symbolHooks[] = {
        {
            {LR"(void __cdecl winrt::Taskbar::implementation::ContextMenus::ShowTaskbarSettingsContextMenu(struct winrt::Windows::UI::Xaml::FrameworkElement const &,struct winrt::WindowsUdk::UI::Shell::TaskbarSettings const &,struct winrt::Windows::UI::Xaml::Input::ContextRequestedEventArgs const &,unsigned __int64))"},
            &ShowTaskbarSettingsContextMenu_Original,
            ShowTaskbarSettingsContextMenu_Hook,
        },
    };

    return WindhawkUtils::HookSymbols(module, symbolHooks,
                                      ARRAYSIZE(symbolHooks));
}

void HandleLoadedModule(HMODULE module, LPCWSTR libFileName) {
    if (!module || !libFileName || g_taskbarViewHooked) {
        return;
    }

    LPCWSTR fileName = wcsrchr(libFileName, L'\\');
    fileName = fileName ? fileName + 1 : libFileName;
    if (_wcsicmp(fileName, L"Taskbar.View.dll") != 0) {
        return;
    }

    if (!g_taskbarViewHooked.exchange(true)) {
        Wh_Log(L"Taskbar.View.dll loaded");
        if (HookTaskbarViewSymbols(module)) {
            Wh_ApplyHookOperations();
            StartTaskbarSettingsFunctionsLookup();
        } else {
            Wh_Log(L"Failed to hook Taskbar.View.dll symbols");
        }
    }
}

using LoadLibraryExW_t = decltype(&LoadLibraryExW);
LoadLibraryExW_t LoadLibraryExW_Original;
HMODULE WINAPI LoadLibraryExW_Hook(LPCWSTR lpLibFileName,
                                   HANDLE hFile,
                                   DWORD dwFlags) {
    HMODULE module = LoadLibraryExW_Original(lpLibFileName, hFile, dwFlags);
    if (module && !g_unloading) {
        HandleLoadedModule(module, lpLibFileName);
    }
    return module;
}

}  // namespace

BOOL Wh_ModInit() {
    Wh_Log(L">");

    LoadSettings();

    if (HMODULE module = GetModuleHandle(L"Taskbar.View.dll")) {
        g_taskbarViewHooked = true;
        if (!HookTaskbarViewSymbols(module)) {
            Wh_Log(L"Failed to hook Taskbar.View.dll symbols");
            return FALSE;
        }
        StartTaskbarSettingsFunctionsLookup();
    } else {
        Wh_Log(L"Taskbar.View.dll not loaded yet, hooking LoadLibraryExW");

        HMODULE kernelBase = GetModuleHandle(L"kernelbase.dll");
        auto pLoadLibraryExW = (decltype(&LoadLibraryExW))GetProcAddress(
            kernelBase, "LoadLibraryExW");
        WindhawkUtils::SetFunctionHook(pLoadLibraryExW, LoadLibraryExW_Hook,
                                       &LoadLibraryExW_Original);
    }

    return TRUE;
}

void Wh_ModUninit() {
    Wh_Log(L">");
    g_unloading = true;

    if (HANDLE thread = g_lookupThread.exchange(nullptr)) {
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
}

void Wh_ModSettingsChanged() {
    Wh_Log(L">");
    LoadSettings();
}