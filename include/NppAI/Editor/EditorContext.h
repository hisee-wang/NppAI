#pragma once
#include "../Common.h"
#include "PluginInterface.h"
namespace EditorContext {
  std::wstring SelectedText(HWND scintilla);
  std::wstring CurrentDocument(HWND scintilla);
  std::wstring CurrentFilePath(HWND npp);
}
