#pragma once
#include "../Common.h"
#include <WebView2.h>

class WebViewHost {
public:
  bool Initialize(HWND parent);
  void Resize(const RECT& rc);
  void Navigate(const std::wstring& path);
  void PostJson(const nlohmann::json& value);
  void Close();
  ~WebViewHost() { Close(); }
  // Called by asynchronous WebView2 COM completion/event handlers.
  void OnMessage(const std::wstring& jsonText);
  void OnEnvironment(HRESULT error, ICoreWebView2Environment* environment);
  void OnController(HRESULT error, ICoreWebView2Controller* controller);
private:
  HWND parent_ = nullptr;
  HMODULE loader_ = nullptr;
  ICoreWebView2Environment* env_ = nullptr;
  ICoreWebView2Controller* controller_ = nullptr;
  ICoreWebView2* webview_ = nullptr;
  EventRegistrationToken messageToken_{};
  std::wstring pendingPath_;
  bool comInitialized_ = false;
};
