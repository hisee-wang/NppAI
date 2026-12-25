#pragma once
#include "../Common.h"
#include "../Plugin.h"
class DockPanel {
public:
  static DockPanel& Instance();
  bool Create(HWND npp);
  void Show(bool visible = true);
  HWND Handle() const { return hwnd_; }
  void PostChunk(std::string text);
  void PostDone(bool ok, std::string message);
private:
  HWND hwnd_ = nullptr;
  HWND webviewHost_ = nullptr;
  bool created_ = false;
  static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
  LRESULT HandleMessage(UINT, WPARAM, LPARAM);
};
