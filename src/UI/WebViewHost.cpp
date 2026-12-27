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
#include <new>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <ctime>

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
    0x57213F19, 0x00E6, 0x49FA,
    { 0x8E, 0x07, 0x89, 0x8E, 0xA0, 0x1E, 0xCB, 0xD2 }
};

static const IID IID_NppAI_NavigationCompletedHandler =
{
    0x9F760F8A, 0xFB79, 0x42BE,
    { 0x99, 0x90, 0x7B, 0x56, 0x90, 0x0F, 0xA9, 0xC7 }
};

namespace {
std::atomic_bool g_cancel{false};
std::atomic_bool g_request_active{false};
std::mutex g_request_mutex;
std::string g_active_request_id;

std::wstring logFilePath() {
    wchar_t root[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", root, MAX_PATH);
    if (!n || n >= MAX_PATH) return L"";
    std::filesystem::path dir = std::filesystem::path(root) / L"NppAI" / L"logs";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return L"";
    return (dir / L"webview.log").wstring();
}

void logLine(const std::wstring& message) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t prefix[96]{};
    swprintf(prefix, 96, L"[%04u-%02u-%02u %02u:%02u:%02u.%03u] ",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    std::wstring line = prefix + message + L"\r\n";
    OutputDebugStringW((L"[NppAI] " + line).c_str());
    const std::wstring path = logFilePath();
    if (path.empty()) return;
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    int bytes = WideCharToMultiByte(CP_UTF8, 0, line.data(), (int)line.size(), nullptr, 0, nullptr, nullptr);
    if (bytes > 0) {
        std::string utf8((size_t)bytes, '\0');
        WideCharToMultiByte(CP_UTF8, 0, line.data(), (int)line.size(), utf8.data(), bytes, nullptr, nullptr);
        DWORD written = 0;
        WriteFile(file, utf8.data(), (DWORD)utf8.size(), &written, nullptr);
    }
    CloseHandle(file);
}

std::wstring hrText(const wchar_t* operation, HRESULT hr) {
    wchar_t b[256]{};
    swprintf(b, 256, L"%ls HRESULT=0x%08X", operation, (unsigned int)hr);
    return b;
}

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

class NavigationCompletedHandler final : public RefCountedHandlerBase<ICoreWebView2NavigationCompletedEventHandler> {
public:
    explicit NavigationCompletedHandler(WebViewHost* owner) : owner_(owner) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, IID_NppAI_NavigationCompletedHandler)) {
            *object = static_cast<ICoreWebView2NavigationCompletedEventHandler*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*,
        ICoreWebView2NavigationCompletedEventArgs* args) override {
        owner_->OnNavigationCompleted(S_OK, args);
        return S_OK;
    }
private:
    WebViewHost* owner_;
};
}

bool WebViewHost::Initialize(HWND parent) {
    if (parent_ && parent_ != parent) Close();
    parent_ = parent;
    closing_ = false;
    ready_ = false;
    pageLoaded_ = false;
    lastError_.clear();
    logLine(L"Initialize: begin");

    HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(comHr)) {
        comInitialized_ = true; // S_FALSE also requires CoUninitialize.
        logLine(hrText(L"CoInitializeEx", comHr));
    } else {
        lastError_ = hrText(L"CoInitializeEx failed", comHr);
        logLine(lastError_);
        return false;
    }

    HMODULE self = GetModuleHandleW(L"NppAI.dll");
    wchar_t modulePath[MAX_PATH]{};
    std::wstring loaderPath = L"WebView2Loader.dll";
    if (self && GetModuleFileNameW(self, modulePath, MAX_PATH)) {
        std::wstring full(modulePath);
        auto slash = full.find_last_of(L"\\/");
        if (slash != std::wstring::npos) loaderPath = full.substr(0, slash + 1) + L"WebView2Loader.dll";
    }
    logLine(L"Loader path: " + loaderPath);
    loader_ = LoadLibraryW(loaderPath.c_str());
    if (!loader_) {
        DWORD e = GetLastError();
        wchar_t b[128]{}; swprintf(b, 128, L"LoadLibraryW failed, GetLastError=%lu", e);
        lastError_ = b; logLine(lastError_); return false;
    }
    logLine(L"WebView2Loader loaded successfully");

    auto proc = GetProcAddress(loader_, "CreateCoreWebView2EnvironmentWithOptions");
    if (!proc) {
        DWORD e = GetLastError();
        wchar_t b[128]{}; swprintf(b, 128, L"GetProcAddress failed, GetLastError=%lu", e);
        lastError_ = b; logLine(lastError_); return false;
    }
    auto createEnvironment = reinterpret_cast<CreateEnvironmentFn>(proc);
    logLine(L"CreateCoreWebView2EnvironmentWithOptions resolved");

    wchar_t userData[MAX_PATH]{};
    DWORD len = ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\NppAI\\WebView2", userData, MAX_PATH);
    if (!len || len > MAX_PATH) {
        lastError_ = L"Cannot resolve LOCALAPPDATA WebView2 user data directory";
        logLine(lastError_); return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(userData, ec);
    if (ec) {
        lastError_ = L"Cannot create WebView2 user data directory: " + widen(ec.message());
        logLine(lastError_); return false;
    }
    logLine(L"User data directory: " + std::wstring(userData));

    auto* handler = new (std::nothrow) EnvironmentHandler(this);
    if (!handler) { lastError_ = L"Cannot allocate EnvironmentHandler"; logLine(lastError_); return false; }
    HRESULT hr = createEnvironment(nullptr, userData, nullptr, handler);
    handler->Release();
    logLine(hrText(L"CreateEnvironment request", hr));
    if (FAILED(hr)) { lastError_ = hrText(L"CreateEnvironment request failed", hr); return false; }

    logLine(L"Environment creation request submitted; waiting for async callback");
    return true; // Request accepted; Ready is set only after Controller succeeds.
}

void WebViewHost::OnEnvironment(HRESULT error, ICoreWebView2Environment* environment) {
    if (closing_) return;
    logLine(hrText(L"Environment callback", error));
    if (FAILED(error) || !environment) {
        lastError_ = hrText(L"WebView2 environment creation failed", error);
        logLine(lastError_);
        DockPanel::Instance().SetWebViewState(false, lastError_);
        return;
    }
    env_ = environment;
    env_->AddRef();
    logLine(L"Environment callback succeeded");

    auto* handler = new (std::nothrow) ControllerHandler(this);
    if (!handler) {
        lastError_ = L"Cannot allocate ControllerHandler";
        logLine(lastError_); DockPanel::Instance().SetWebViewState(false, lastError_); return;
    }
    HRESULT hr = env_->CreateCoreWebView2Controller(parent_, handler);
    handler->Release();
    logLine(hrText(L"CreateCoreWebView2Controller request", hr));
    if (FAILED(hr)) {
        lastError_ = hrText(L"Controller creation request failed", hr);
        DockPanel::Instance().SetWebViewState(false, lastError_);
    }
}

void WebViewHost::OnController(HRESULT error, ICoreWebView2Controller* controller) {
    if (closing_) return;
    logLine(hrText(L"Controller callback", error));
    if (FAILED(error) || !controller) {
        lastError_ = hrText(L"WebView2 controller initialization failed", error);
        DockPanel::Instance().SetWebViewState(false, lastError_); return;
    }
    controller_ = controller;
    controller_->AddRef();

    HRESULT hr = controller_->get_CoreWebView2(&webview_);
    logLine(hrText(L"get_CoreWebView2", hr));
    if (FAILED(hr) || !webview_) {
        lastError_ = hrText(L"get_CoreWebView2 failed", hr);
        DockPanel::Instance().SetWebViewState(false, lastError_); return;
    }

    auto* messageHandler = new (std::nothrow) MessageHandler(this);
    if (!messageHandler) {
        lastError_ = L"Cannot allocate MessageHandler";
        DockPanel::Instance().SetWebViewState(false, lastError_); return;
    }
    hr = webview_->add_WebMessageReceived(messageHandler, &messageToken_);
    messageHandler->Release();
    logLine(hrText(L"add_WebMessageReceived", hr));
    if (FAILED(hr)) {
        lastError_ = hrText(L"Register WebMessageReceived failed", hr);
        DockPanel::Instance().SetWebViewState(false, lastError_); return;
    }

    auto* navigationHandler = new (std::nothrow) NavigationCompletedHandler(this);
    if (!navigationHandler) {
        lastError_ = L"Cannot allocate NavigationCompletedHandler";
        DockPanel::Instance().SetWebViewState(false, lastError_); return;
    }
    hr = webview_->add_NavigationCompleted(navigationHandler, &navigationToken_);
    navigationHandler->Release();
    logLine(hrText(L"add_NavigationCompleted", hr));
    if (FAILED(hr)) {
        lastError_ = hrText(L"Register NavigationCompleted failed", hr);
        DockPanel::Instance().SetWebViewState(false, lastError_); return;
    }

    RECT rc{};
    GetClientRect(parent_, &rc);
    hr = controller_->put_Bounds(rc);
    logLine(hrText(L"Controller put_Bounds", hr));
    controller_->put_IsVisible(TRUE);

    ready_ = true;
    logLine(L"WebView2 controller ready");
    DockPanel::Instance().SetWebViewState(true);
    if (!pendingPath_.empty()) Navigate(pendingPath_);
}

void WebViewHost::OnNavigationCompleted(HRESULT error, ICoreWebView2NavigationCompletedEventArgs* args) {
    if (closing_) return;
    logLine(hrText(L"NavigationCompleted callback", error));
    if (FAILED(error) || !args) {
        lastError_ = hrText(L"NavigationCompleted event failed", error);
        logLine(lastError_); return;
    }
    BOOL success = FALSE;
    HRESULT hr = args->get_IsSuccess(&success);
    logLine(hrText(L"NavigationCompleted get_IsSuccess", hr));
    if (SUCCEEDED(hr) && success) {
        logLine(L"HTML navigation completed successfully");
        pageLoaded_ = true;
        DockPanel::Instance().OnPageReady();
        return;
    }
    COREWEBVIEW2_WEB_ERROR_STATUS status = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
    args->get_WebErrorStatus(&status);
    wchar_t b[160]{};
    swprintf(b, 160, L"HTML navigation failed; WebErrorStatus=%d", (int)status);
    lastError_ = b;
    logLine(lastError_);
    DockPanel::Instance().SetWebViewState(false, lastError_);
}

void WebViewHost::Resize(const RECT& rc) {
    if (controller_) {
        HRESULT hr = controller_->put_Bounds(rc);
        if (FAILED(hr)) logLine(hrText(L"Resize put_Bounds failed", hr));
    }
}
void WebViewHost::Navigate(const std::wstring& path) {
    pendingPath_ = path;
    logLine(L"Navigate requested: " + path);
    if (!webview_) { logLine(L"Navigate deferred: CoreWebView2 is not ready yet"); return; }

    wchar_t url[32768]{};
    DWORD length = static_cast<DWORD>(_countof(url));
    HRESULT hr = UrlCreateFromPathW(path.c_str(), url, &length, 0);
    logLine(hrText(L"UrlCreateFromPath", hr));
    if (FAILED(hr)) { lastError_ = hrText(L"URL conversion failed", hr); logLine(lastError_); DockPanel::Instance().SetWebViewState(false, lastError_); return; }

    logLine(L"Navigate URL: " + std::wstring(url));
    hr = webview_->Navigate(url);
    logLine(hrText(L"ICoreWebView2::Navigate", hr));
    if (FAILED(hr)) {
        lastError_ = hrText(L"Navigate failed", hr);
        DockPanel::Instance().SetWebViewState(false, lastError_);
    }
}

void WebViewHost::PostJson(const nlohmann::json& value) {
  if (!webview_ || !ready_ || closing_) {
      logLine(L"PostJson skipped: WebView2 is not ready or is closing.");
      return;
  }
  std::wstring text = widen(value.dump());
  const HRESULT hr = webview_->PostWebMessageAsJson(text.c_str());
  if (FAILED(hr)) logLine(hrText(L"PostWebMessageAsJson failed", hr));
}
void WebViewHost::Close() {
    closing_ = true;
    ready_ = false;
    pageLoaded_ = false;
    if (webview_) {
        if (navigationToken_.value) webview_->remove_NavigationCompleted(navigationToken_);
        if (messageToken_.value) webview_->remove_WebMessageReceived(messageToken_);
        webview_->Release(); webview_ = nullptr;
    }
    navigationToken_.value = 0;
    messageToken_.value = 0;
    if (controller_) { controller_->Close(); controller_->Release(); controller_ = nullptr; }
    if (env_) { env_->Release(); env_ = nullptr; }
    if (loader_) { FreeLibrary(loader_); loader_ = nullptr; }
    if (comInitialized_) { CoUninitialize(); comInitialized_ = false; }
    parent_ = nullptr;
    logLine(L"WebViewHost closed");
}

void WebViewHost::OnMessage(const std::wstring& text) {
    using json = nlohmann::json;
    auto& config = ConfigManager::Instance();

    auto sendModels = [this, &config](const char* responseType = "models") {
        json items = json::array();
        const auto models = config.Models();
        for (const auto& m : models) {
            items.push_back({
                {"name", narrow(m.name)},
                {"baseUrl", narrow(m.baseUrl)},
                {"apiKey", narrow(m.apiKey)},
                {"model", narrow(m.model)},
                {"temperature", m.temperature},
                {"maxTokens", m.maxTokens}
            });
        }
        PostJson({{"type", responseType}, {"items", items},
                  {"active", config.ActiveModel()},
                  {"configPath", narrow(config.ConfigPath())}});
    };

    auto modelFromJson = [](const json& value) {
        ModelConfig model;
        model.name = widen(value.value("name", std::string()));
        model.baseUrl = widen(value.value("baseUrl", std::string()));
        model.apiKey = widen(value.value("apiKey", std::string()));
        model.model = widen(value.value("model", std::string()));
        model.temperature = value.value("temperature", 0.3);
        model.maxTokens = value.value("maxTokens", 8192);
        return model;
    };

    try {
        const json j = json::parse(narrow(text));
        const std::string type = j.value("type", "");

        if (type == "send") {
            const std::string requestId = j.value("requestId", std::string());
            if (g_request_active.exchange(true)) {
                PostJson({{"type", "done"}, {"requestId", requestId}, {"ok", false},
                          {"message", "Another AI request is still running. Wait for it to finish or stop it first."}});
                return;
            }
            {
                std::lock_guard<std::mutex> lock(g_request_mutex);
                g_active_request_id = requestId;
            }
            g_cancel = false;
            std::vector<ChatMessage> messages;
            messages.push_back({"system", "You are a helpful programming assistant. Answer in the user's language. Do not claim to edit files."});
            for (const auto& x : j.value("messages", json::array()))
                messages.push_back({x.value("role", "user"), x.value("content", "")});

            const auto models = config.Models();
            const int index = config.ActiveModel();
            if (models.empty()) {
                DockPanel::Instance().PostDone(requestId, false, "No model configured. Open Model Settings first.");
                { std::lock_guard<std::mutex> lock(g_request_mutex); g_active_request_id.clear(); }
                g_request_active = false;
                return;
            }
            AIClient::Start(models[std::min(index, static_cast<int>(models.size()) - 1)],
                std::move(messages), &g_cancel, requestId,
                [requestId](const std::string& id, const std::string& chunk) {
                    DockPanel::Instance().PostChunk(id.empty() ? requestId : id, chunk);
                },
                [requestId](const std::string& id, bool ok, const std::string& error) {
                    DockPanel::Instance().PostDone(id.empty() ? requestId : id, ok, error);
                    { std::lock_guard<std::mutex> lock(g_request_mutex); if (g_active_request_id == requestId) g_active_request_id.clear(); }
                    g_request_active = false;
                });
        } else if (type == "stop") {
            const std::string stopId = j.value("requestId", std::string());
            std::lock_guard<std::mutex> lock(g_request_mutex);
            if (!stopId.empty() && stopId == g_active_request_id) g_cancel = true;
        } else if (type == "addSelection") {
            const auto selected = EditorContext::SelectedText(g_nppData._scintillaMainHandle);
            PostJson({{"type", "context"}, {"label", "Selection"}, {"content", narrow(selected)}});
        } else if (type == "addDocument") {
            const auto document = EditorContext::CurrentDocument(g_nppData._scintillaMainHandle);
            PostJson({{"type", "context"}, {"label", "Current document"}, {"content", narrow(document)}});
        } else if (type == "getModels" || type == "refreshModels") {
            sendModels();
        } else if (type == "setActiveModel") {
            const int index = j.value("index", -1);
            const bool ok = config.SetActiveModel(index) && config.Save();
            PostJson({{"type", "activeModelChanged"}, {"ok", ok},
                      {"active", config.ActiveModel()},
                      {"message", ok ? "Default model updated." : "Invalid model selection or configuration save failed."}});
            sendModels();
        } else if (type == "saveModel") {
            const int index = j.value("index", -1);
            if (!j.contains("model") || !j["model"].is_object()) {
                PostJson({{"type", "modelSaved"}, {"ok", false}, {"message", "Model data is missing."}});
                return;
            }
            ModelConfig model = modelFromJson(j["model"]);
            if (model.name.empty() || model.baseUrl.empty() || model.model.empty()) {
                PostJson({{"type", "modelSaved"}, {"ok", false},
                          {"message", "Name, API Base URL and Model are required."}});
                return;
            }
            const int savedIndex = (index >= 0 && index < static_cast<int>(config.Models().size()))
                ? index : static_cast<int>(config.Models().size());
            const bool ok = config.Upsert(model, index) && config.Save();
            PostJson({{"type", "modelSaved"}, {"ok", ok}, {"index", savedIndex},
                      {"message", ok ? "Model configuration saved." : "Could not save models.json."}});
            sendModels();
        } else if (type == "deleteModel") {
            const int index = j.value("index", -1);
            const bool ok = config.Remove(index) && config.Save();
            PostJson({{"type", "modelDeleted"}, {"ok", ok},
                      {"message", ok ? "Model deleted." : "Could not delete model."}});
            sendModels();
        } else if (type == "testModel") {
            if (!j.contains("model") || !j["model"].is_object()) {
                PostJson({{"type", "testResult"}, {"ok", false}, {"message", "Model data is missing."}});
                return;
            }
            ModelConfig model = modelFromJson(j["model"]);
            if (model.baseUrl.empty() || model.model.empty()) {
                PostJson({{"type", "testResult"}, {"ok", false},
                          {"message", "API Base URL and Model are required."}});
                return;
            }
            PostJson({{"type", "testStarted"}, {"message", "Testing model connection..."}});
            AIClient::TestConnection(model, [](bool ok, const std::string& message) {
                DockPanel::Instance().PostWebMessage({
                    {"type", "testResult"}, {"ok", ok}, {"message", message}
                });
            });
        } else if (type == "getConfigPath") {
            PostJson({{"type", "configPath"}, {"path", narrow(config.ConfigPath())}});
        }
    } catch (const std::exception& e) {
        PostJson({{"type", "error"}, {"message", std::string("Invalid UI message: ") + e.what()}});
    } catch (...) {
        PostJson({{"type", "error"}, {"message", "Invalid UI message."}});
    }
}
