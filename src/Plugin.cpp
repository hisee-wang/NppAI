
#include "NppAI/Plugin.h"
#include "NppAI/UI/DockPanel.h"
#include "NppAI/Config/ConfigManager.h"

#include <cwchar>

NppData g_nppData{};

namespace {

FuncItem g_items[4]{};

ShortcutKey g_shortcut{true, true, false, 'I'};

constexpr const wchar_t* kPluginName = L"NppAI";
constexpr const wchar_t* kPluginVersion = L"1.0.0";
constexpr const wchar_t* kGitHubUrl =
    L"https://github.com/hisee-wang/NppAI";

// ---------------------------------------------------------
// Menu registration
// ---------------------------------------------------------

void setMenuItem(
    int index,
    const wchar_t* name,
    PFUNCPLUGINCMD callback,
    ShortcutKey* shortcut = nullptr)
{
    std::wcsncpy(g_items[index]._itemName, name, menuItemSize - 1);
    g_items[index]._itemName[menuItemSize - 1] = L'\0';

    g_items[index]._pFunc = callback;
    g_items[index]._pShKey = shortcut;
}

// ---------------------------------------------------------
// About NppAI
// ---------------------------------------------------------

void AboutNppAI()
{
    wchar_t message[1024]{};

    swprintf(
        message,
        1024,
        L"NppAI - AI Assistant for Notepad++\n\n"
        L"Version: %ls\n"
        L"Architecture: Windows x64\n"
        L"Interface: Microsoft WebView2\n"
        L"Model API: OpenAI-compatible API\n\n"
        L"Features:\n"
        L"  - Multiple AI model configurations\n"
        L"  - Local and remote model support\n"
        L"  - Code selection context\n"
        L"  - Document context\n"
        L"  - Markdown response rendering\n"
        L"  - Streaming AI responses\n\n"
        L"Project:\n"
        L"%ls\n\n"
        L"Copyright (c) 2026 NppAI",
        kPluginVersion,
        kGitHubUrl
    );

    MessageBoxW(
        g_nppData._nppHandle,
        message,
        L"About NppAI",
        MB_OK | MB_ICONINFORMATION
    );
}

} // namespace

// ---------------------------------------------------------
// Notepad++ Plugin Interface
// ---------------------------------------------------------

extern "C" __declspec(dllexport)
const wchar_t* getName()
{
    return kPluginName;
}

extern "C" __declspec(dllexport)
BOOL isUnicode()
{
    return TRUE;
}

extern "C" __declspec(dllexport)
FuncItem* getFuncsArray(int* count)
{
    if (count)
        *count = 4;

    setMenuItem(0, L"Show NppAI", ShowNppAI, &g_shortcut);
    setMenuItem(1, L"Model Settings...", OpenSettings);
    setMenuItem(2, L"Hide NppAI", HideNppAI);
    setMenuItem(3, L"About NppAI", AboutNppAI);

    return g_items;
}

extern "C" __declspec(dllexport)
void setInfo(NppData data)
{
    g_nppData = data;
    ConfigManager::Instance().Load();
}

extern "C" __declspec(dllexport)
void beNotified(SCNotification* notification)
{
    if (!notification)
        return;

    switch (notification->nmhdr.code) {

    case NPPN_READY:
        if (!DockPanel::Instance().Create(g_nppData._nppHandle))
            OutputDebugStringW(
                L"[NppAI] Docking panel registration failed on NPPN_READY.\r\n"
            );
        break;

    case NPPN_SHUTDOWN:
        DockPanel::Instance().Shutdown();
        break;

    default:
        break;
    }
}

extern "C" __declspec(dllexport)
LRESULT messageProc(UINT, WPARAM, LPARAM)
{
    return 0;
}

// ---------------------------------------------------------
// Plugin Commands
// ---------------------------------------------------------

void ShowNppAI()
{
    DockPanel::Instance().Show(true);
}

void ToggleNppAI()
{
    DockPanel::Instance().Show(true);
}

void OpenSettings()
{
    // Model settings are currently exposed by the chat UI toolbar.
    DockPanel::Instance().Show(true);
}

void HideNppAI()
{
    DockPanel::Instance().Show(false);
}
