#include "NppAI/Plugin.h"
#include "NppAI/UI/DockPanel.h"
#include "NppAI/Config/ConfigManager.h"

#include <cwchar>

NppData g_nppData{};

namespace {
FuncItem g_items[3]{};
ShortcutKey g_shortcut{true, true, false, 'I'};
constexpr const wchar_t* kPluginName = L"NppAI";

void setMenuItem(int index, const wchar_t* name, PFUNCPLUGINCMD callback, ShortcutKey* shortcut = nullptr) {
    std::wcsncpy(g_items[index]._itemName, name, menuItemSize - 1);
    g_items[index]._itemName[menuItemSize - 1] = L'\0';
    g_items[index]._pFunc = callback;
    g_items[index]._pShKey = shortcut;
}
}

extern "C" __declspec(dllexport) const wchar_t* getName() {
    return kPluginName;
}

extern "C" __declspec(dllexport) BOOL isUnicode() {
    return TRUE;
}

extern "C" __declspec(dllexport) FuncItem* getFuncsArray(int* count) {
    if (count)
        *count = 3;

    setMenuItem(0, L"Show NppAI", ShowNppAI, &g_shortcut);
    setMenuItem(1, L"Model Settings...", OpenSettings);
    setMenuItem(2, L"Hide NppAI", HideNppAI);

    return g_items;
}

extern "C" __declspec(dllexport) void setInfo(NppData data) {
    // setInfo can be called before Notepad++ has completed its UI startup.
    // Store host handles here; register the Docking panel on NPPN_READY.
    g_nppData = data;
    ConfigManager::Instance().Load();
}

extern "C" __declspec(dllexport) void beNotified(SCNotification* notification) {
    if (!notification)
        return;

    switch (notification->nmhdr.code) {
    case NPPN_READY:
        if (!DockPanel::Instance().Create(g_nppData._nppHandle))
            OutputDebugStringW(L"[NppAI] Docking panel registration failed on NPPN_READY.\r\n");
        break;

    case NPPN_SHUTDOWN:
        DockPanel::Instance().Shutdown();
        break;

    default:
        break;
    }
}

extern "C" __declspec(dllexport) LRESULT messageProc(UINT, WPARAM, LPARAM) {
    return 0;
}

void ShowNppAI() {
    DockPanel::Instance().Show(true);
}

void ToggleNppAI() {
    DockPanel::Instance().Show(true);
}

void OpenSettings() {
    // Model settings are currently exposed by the chat UI toolbar.
    DockPanel::Instance().Show(true);
}

void HideNppAI() {
    DockPanel::Instance().Show(false);
}
