#include "NppAI/UI/WebViewHost.h"
#include "NppAI/UI/DockPanel.h"
#include "NppAI/AI/AIClient.h"
#include "NppAI/Config/ConfigManager.h"
#include "NppAI/Editor/EditorContext.h"
#include "NppAI/Plugin.h"
#include <shlwapi.h>
#include <filesystem>
#include <system_error>
#include <cstdio>
#include <algorithm>
#include <atomic>

using CreateEnvironmentFn = HRESULT (STDAPICALLTYPE *)(PCWSTR, PCWSTR,
    ICoreWebView2EnvironmentOptions*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);

// WebView2 COM Interface IDs
// Explicit IID definitions for MinGW-w64 compatibility.

static const IID IID_NppAI_EnvironmentCompletedHandler =
{
    0x4E8A3389,
    0xC9D8,
    0x4BD2,
    { 0xB6, 0xB5, 0x12, 0x4F, 0xEE, 0x6C, 0xC1, 0x4D }
};

static const IID IID_NppAI_ControllerCompletedHandler =
{
    0x6C4819F3,
    0xC9B7,
    0x4260,
    { 0x81, 0x27, 0xC9, 0xF5, 0xBD, 0xE7, 0xF6, 0x8C }
};

static const IID IID_NppAI_WebMessageReceivedHandler =
{
    0x57213F19,
    0x00E6,
    0x49FA,
    { 0x8E, 0x07, 0x89, 0x8E, 0xA0, 0x1E, 0xCB, 0xD2 }
};

namespace {
std::atomic_bool g_cancel{false};
std::string narrow(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)n, '\0');
  if (n) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}
std::wstring widen(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

template<class Interface>
class RefCountedHandlerBase : public Interface {
public:
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
  ULONG STDMETHODCALLTYPE Release() override {
    ULONG n = --refs_;
    if (!n) delete this;
    return n;
  }
protected:
  virtual ~RefCountedHandlerBase() = default;
  std::atomic<ULONG> refs_{1};
};

class EnvironmentHandler final : public RefCountedHandlerBase<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler> {
public:
  explicit EnvironmentHandler(WebViewHost* owner) : owner_(owner) {}
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (IsEqualIID(iid, IID_IUnknown) ||
    IsEqualIID(iid, IID_NppAI_EnvironmentCompletedHandler)) {
      *object = static_cast<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*>(this);
      AddRef(); return S_OK;
    }
    return E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE Invoke(HRESULT error, ICoreWebView2Environment* environment) override {
    owner_->OnEnvironment(error, environment); return S_OK;
  }
private: WebViewHost* owner_;
};

class ControllerHandler final : public RefCountedHandlerBase<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> {
public:
  explicit ControllerHandler(WebViewHost* owner) : owner_(owner) {}
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (IsEqualIID(iid, IID_IUnknown) ||
    IsEqualIID(iid, IID_NppAI_ControllerCompletedHandler)) {
      *object = static_cast<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler*>(this);
      AddRef(); return S_OK;
    }
    return E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE Invoke(HRESULT error, ICoreWebView2Controller* controller) override {
    owner_->OnController(error, controller); return S_OK;
  }
private: WebViewHost* owner_;
};

class MessageHandler final : public RefCountedHandlerBase<ICoreWebView2WebMessageReceivedEventHandler> {
public:
  explicit MessageHandler(WebViewHost* owner) : owner_(owner) {}
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (IsEqualIID(iid, IID_IUnknown) ||
    IsEqualIID(iid, IID_NppAI_WebMessageReceivedHandler)) {
      *object = static_cast<ICoreWebView2WebMessageReceivedEventHandler*>(this);
      AddRef(); return S_OK;
    }
    return E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE Invoke(
      ICoreWebView2*,
      ICoreWebView2WebMessageReceivedEventArgs* args) override
  {
      if (!args)
          return S_OK;
  
      LPWSTR value = nullptr;
  
      // 优先尝试读取普通字符串
      HRESULT hr = args->TryGetWebMessageAsString(&value);
  
      // 如果不是字符串，则读取 JSON 对象
      if (FAILED(hr))
      {
          value = nullptr;
          hr = args->get_WebMessageAsJson(&value);
      }
  
      if (SUCCEEDED(hr) && value)
      {
          owner_->OnMessage(value);
          CoTaskMemFree(value);
      }
  
      return S_OK;
  }
private: WebViewHost* owner_;
};
}

bool WebViewHost::Initialize(HWND parent) {
  parent_ = parent;
  HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (SUCCEEDED(comHr)) comInitialized_ = true;
  else return false; // WebView2 requires an STA UI thread; do not continue on RPC_E_CHANGED_MODE.

  HMODULE self = GetModuleHandleW(L"NppAI.dll");
  wchar_t modulePath[MAX_PATH]{};
  std::wstring loaderPath = L"WebView2Loader.dll";
  if (self && GetModuleFileNameW(self, modulePath, MAX_PATH)) {
    std::wstring full(modulePath);
    auto slash = full.find_last_of(L"\\/");
    if (slash != std::wstring::npos) loaderPath = full.substr(0, slash + 1) + L"WebView2Loader.dll";
  }
  loader_ = LoadLibraryW(loaderPath.c_str());
  if (!loader_) return false;
  auto createEnvironment = reinterpret_cast<CreateEnvironmentFn>(GetProcAddress(loader_, "CreateCoreWebView2EnvironmentWithOptions"));
  if (!createEnvironment) return false;

  // WebView2 user data directory
  wchar_t localAppData[MAX_PATH]{};
  
  DWORD len = ExpandEnvironmentStringsW(
      L"%LOCALAPPDATA%\\NppAI\\WebView2",
      localAppData,
      MAX_PATH
  );
  
  if (len == 0 || len > MAX_PATH) {
      OutputDebugStringW(L"[NppAI] Cannot resolve WebView2 user data directory.\r\n");
      return false;
  }
  
  std::error_code ec;
  std::filesystem::create_directories(localAppData, ec);
  
  if (ec) {
      OutputDebugStringW(L"[NppAI] Cannot create WebView2 user data directory.\r\n");
      return false;
  }
  
  auto* handler = new EnvironmentHandler(this);
  
  HRESULT hr = createEnvironment(
      nullptr,
      localAppData,
      nullptr,
      handler
  );
  
  handler->Release();
  
  if (FAILED(hr)) {
      wchar_t msg[256]{};
      swprintf_s(
          msg,
          L"[NppAI] CreateEnvironment failed: HRESULT=0x%08X\r\n",
          static_cast<unsigned int>(hr)
      );
      OutputDebugStringW(msg);
      return false;
  }
  
  return true;
}

void WebViewHost::OnEnvironment(HRESULT error, ICoreWebView2Environment* environment) {
  if (FAILED(error) || !environment) {
    OutputDebugStringW(L"[NppAI] WebView2 environment creation failed.\r\n");
    MessageBoxW(parent_, L"WebView2 could not create its browser environment. Verify the Evergreen Runtime installation.", L"NppAI - WebView2", MB_OK | MB_ICONERROR);
    return;
  }

  env_ = environment;
  env_->AddRef();

  auto* handler = new ControllerHandler(this);
  HRESULT hr = env_->CreateCoreWebView2Controller(parent_, handler);
  handler->Release();

  if (FAILED(hr)) {
    OutputDebugStringW(L"[NppAI] WebView2 controller creation request failed.\r\n");
    MessageBoxW(parent_, L"WebView2 could not create its controller window.", L"NppAI - WebView2", MB_OK | MB_ICONERROR);
  }
}

void WebViewHost::OnController(HRESULT error, ICoreWebView2Controller* controller) {
  if (FAILED(error) || !controller) {
    DockPanel::Instance().PostDone(false, "WebView2 controller initialization failed");
    return;
  }
  controller_ = controller;
  controller_->AddRef();

  HRESULT hr = controller_->get_CoreWebView2(&webview_);
  if (FAILED(hr) || !webview_) {
    OutputDebugStringW(L"[NppAI] WebView2 get_CoreWebView2 failed.\r\n");
    MessageBoxW(parent_, L"WebView2 controller was created, but its CoreWebView2 interface is unavailable.", L"NppAI - WebView2", MB_OK | MB_ICONERROR);
    return;
  }

  auto* messageHandler = new MessageHandler(this);
  hr = webview_->add_WebMessageReceived(messageHandler, &messageToken_);
  messageHandler->Release();
  if (FAILED(hr)) {
    OutputDebugStringW(L"[NppAI] Registering WebView2 message handler failed.\r\n");
    MessageBoxW(parent_, L"NppAI could not register the WebView2 message handler.", L"NppAI - WebView2", MB_OK | MB_ICONERROR);
  }

  RECT rc{};
  GetClientRect(parent_, &rc);
  controller_->put_Bounds(rc);

  if (!pendingPath_.empty())
    Navigate(pendingPath_);
}

void WebViewHost::Resize(const RECT& rc) { if (controller_) controller_->put_Bounds(rc); }
void WebViewHost::Navigate(const std::wstring& path)
{
    pendingPath_ = path;

    if (!webview_)
        return;

    wchar_t url[32768]{};
    DWORD length = static_cast<DWORD>(_countof(url));

    HRESULT hr = UrlCreateFromPathW(
        path.c_str(),
        url,
        &length,
        0
    );

    if (FAILED(hr)) {
        wchar_t msg[256]{};
        swprintf_s(
            msg,
            L"[NppAI] URL conversion failed: HRESULT=0x%08X\r\n",
            static_cast<unsigned int>(hr)
        );
        OutputDebugStringW(msg);
        return;
    }

    hr = webview_->Navigate(url);

    if (FAILED(hr)) {
        wchar_t msg[256]{};
        swprintf_s(
            msg,
            L"[NppAI] Navigate failed: HRESULT=0x%08X\r\n",
            static_cast<unsigned int>(hr)
        );
        OutputDebugStringW(msg);
    }
}
void WebViewHost::PostJson(const nlohmann::json& value) {
  if (!webview_) return;
  std::wstring text = widen(value.dump());
  webview_->PostWebMessageAsJson(text.c_str());
}
void WebViewHost::Close() {
  if (webview_) { if (messageToken_.value) webview_->remove_WebMessageReceived(messageToken_); webview_->Release(); webview_ = nullptr; }
  if (controller_) { controller_->Close(); controller_->Release(); controller_ = nullptr; }
  if (env_) { env_->Release(); env_ = nullptr; }
  if (loader_) { FreeLibrary(loader_); loader_ = nullptr; }
  if (comInitialized_) { CoUninitialize(); comInitialized_ = false; }
}

void WebViewHost::OnMessage(const std::wstring& text) {
  try {
    auto j = nlohmann::json::parse(narrow(text));
    std::string type = j.value("type", "");
    if (type == "send") {
      g_cancel = false;
      std::vector<ChatMessage> messages;
      messages.push_back({"system", "You are a helpful programming assistant. Answer in the user's language. Do not claim to edit files."});
      for (auto& x : j.value("messages", nlohmann::json::array())) messages.push_back({x.value("role", "user"), x.value("content", "")});
      auto models = ConfigManager::Instance().Models();
      int idx = ConfigManager::Instance().ActiveModel();
      if (models.empty()) { DockPanel::Instance().PostDone(false, "No model configured"); return; }
      AIClient::Start(models[std::min(idx, (int)models.size() - 1)], std::move(messages), &g_cancel,
        [](const std::string& s) { DockPanel::Instance().PostChunk(s); },
        [](bool ok, const std::string& e) { DockPanel::Instance().PostDone(ok, e); });
    } else if (type == "stop") {
      g_cancel = true;
    } else if (type == "addSelection") {
      auto s = EditorContext::SelectedText(g_nppData._scintillaMainHandle);
      PostJson({{"type", "context"}, {"label", "Selection"}, {"content", narrow(s)}});
    } else if (type == "addDocument") {
      auto s = EditorContext::CurrentDocument(g_nppData._scintillaMainHandle);
      PostJson({{"type", "context"}, {"label", "Current document"}, {"content", narrow(s)}});
    } else if (type == "getModels") {
      auto models = ConfigManager::Instance().Models();
      nlohmann::json items = nlohmann::json::array();
      for (auto& m : models) items.push_back({{"name", narrow(m.name)}});
      PostJson({{"type", "models"}, {"items", items}, {"active", ConfigManager::Instance().ActiveModel()}});
    }
  } catch (...) {
    PostJson({{"type", "error"}, {"message", "Invalid UI message"}});
  }
}
