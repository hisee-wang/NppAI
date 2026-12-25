#include "NppAI/UI/WebViewHost.h"
#include "NppAI/UI/DockPanel.h"
#include "NppAI/AI/AIClient.h"
#include "NppAI/Config/ConfigManager.h"
#include "NppAI/Editor/EditorContext.h"
#include "NppAI/Plugin.h"
#include <algorithm>
#include <atomic>

using CreateEnvironmentFn = HRESULT (STDAPICALLTYPE *)(PCWSTR, PCWSTR,
    ICoreWebView2EnvironmentOptions*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);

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
    if (IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, __uuidof(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler))) {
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
    if (IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, __uuidof(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler))) {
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
    if (IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, __uuidof(ICoreWebView2WebMessageReceivedEventHandler))) {
      *object = static_cast<ICoreWebView2WebMessageReceivedEventHandler*>(this);
      AddRef(); return S_OK;
    }
    return E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) override {
    LPWSTR value = nullptr;
    if (args && SUCCEEDED(args->TryGetWebMessageAsString(&value)) && value) {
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

  auto* handler = new EnvironmentHandler(this);
  HRESULT hr = createEnvironment(nullptr, nullptr, nullptr, handler);
  handler->Release();
  return SUCCEEDED(hr);
}

void WebViewHost::OnEnvironment(HRESULT error, ICoreWebView2Environment* environment) {
  if (FAILED(error) || !environment) return;
  env_ = environment;
  env_->AddRef();
  auto* handler = new ControllerHandler(this);
  HRESULT hr = env_->CreateCoreWebView2Controller(parent_, handler);
  handler->Release();
  if (FAILED(hr)) DockPanel::Instance().PostDone(false, "WebView2 controller creation failed");
}

void WebViewHost::OnController(HRESULT error, ICoreWebView2Controller* controller) {
  if (FAILED(error) || !controller) {
    DockPanel::Instance().PostDone(false, "WebView2 controller initialization failed");
    return;
  }
  controller_ = controller;
  controller_->AddRef();
  if (FAILED(controller_->get_CoreWebView2(&webview_)) || !webview_) return;
  auto* messageHandler = new MessageHandler(this);
  webview_->add_WebMessageReceived(messageHandler, &messageToken_);
  messageHandler->Release();
  RECT rc{}; GetClientRect(parent_, &rc); controller_->put_Bounds(rc);
  if (!pendingPath_.empty()) Navigate(pendingPath_);
}

void WebViewHost::Resize(const RECT& rc) { if (controller_) controller_->put_Bounds(rc); }
void WebViewHost::Navigate(const std::wstring& path) {
  pendingPath_ = path;
  if (webview_) webview_->Navigate(path.c_str());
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
