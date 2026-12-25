#include "NppAI/Plugin.h"
#include "NppAI/UI/DockPanel.h"
#include "NppAI/Config/ConfigManager.h"
#include "NppAI/Editor/EditorContext.h"

NppData g_nppData{};
static FuncItem g_items[3]{};
static ShortcutKey g_shortcut{true, true, false, 'I'};
static const wchar_t* kPluginName = L"NppAI";

extern "C" __declspec(dllexport) const wchar_t* getName() { return kPluginName; }
extern "C" __declspec(dllexport) BOOL isUnicode() { return TRUE; }
extern "C" __declspec(dllexport) FuncItem* getFuncsArray(int* n) {
  if (n) *n = 3;
  wcsncpy(g_items[0]._itemName, L"Show NppAI", menuItemSize - 1); g_items[0]._pFunc = ShowNppAI; g_items[0]._pShKey = &g_shortcut;
  wcsncpy(g_items[1]._itemName, L"Model Settings...", menuItemSize - 1); g_items[1]._pFunc = OpenSettings;
  wcsncpy(g_items[2]._itemName, L"Hide NppAI", menuItemSize - 1); g_items[2]._pFunc = [] { DockPanel::Instance().Show(false); };
  return g_items;
}
extern "C" __declspec(dllexport) void setInfo(NppData data) {
  g_nppData = data;
  ConfigManager::Instance().Load();
  DockPanel::Instance().Create(data._nppHandle);
}
extern "C" __declspec(dllexport) void beNotified(SCNotification*) {}
extern "C" __declspec(dllexport) LRESULT messageProc(UINT, WPARAM, LPARAM) { return 0; }

void ShowNppAI() { DockPanel::Instance().Show(true); }
void ToggleNppAI() { DockPanel::Instance().Show(true); }
void OpenSettings() { DockPanel::Instance().Show(true); /* Settings UI is exposed from chat toolbar. */ }
