#include "NppAI/UI/DockPanel.h"
#include "NppAI/UI/WebViewHost.h"
#include "NppAI/Plugin.h"

#include "Docking.h"

#include <filesystem>
#include <new>
#include <utility>

namespace {
constexpr wchar_t kWindowClassName[] = L"NppAI_DockingPanelWindow";
constexpr wchar_t kPanelTitle[] = L"NppAI";
constexpr wchar_t kPluginModuleName[] = L"NppAI.dll";
constexpr int kShowCommandIndex = 0; // FuncItem[0] is "Show NppAI".

// Keep the WebViewHost heap-owned so its COM teardown can be performed
// explicitly on the Notepad++ UI thread during NPPN_SHUTDOWN/WM_DESTROY,
// rather than from a DLL static destructor under loader lock.
WebViewHost*& webHostSlot() {
    static WebViewHost* instance = nullptr;
    return instance;
}

WebViewHost* webHost() {
    WebViewHost*& instance = webHostSlot();
    if (!instance)
        instance = new WebViewHost();
    return instance;
}

std::wstring getWebPagePath() {
    HMODULE pluginModule = GetModuleHandleW(kPluginModuleName);
    if (!pluginModule)
        return {};

    wchar_t modulePath[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(pluginModule, modulePath, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return {};

    const std::filesystem::path pluginPath(modulePath);
    return (pluginPath.parent_path() / L"web" / L"index.html").wstring();
}

void debugMessage(const wchar_t* message) {
    OutputDebugStringW(L"[NppAI] ");
    OutputDebugStringW(message);
    OutputDebugStringW(L"\r\n");
}
}

DockPanel& DockPanel::Instance() {
    static DockPanel panel;
    return panel;
}

bool DockPanel::Create(HWND npp) {
    if (registered_ && hwnd_ && IsWindow(hwnd_))
        return true;

    if (!npp || !IsWindow(npp)) {
        debugMessage(L"Cannot create docking panel: invalid Notepad++ window handle.");
        return false;
    }

    npp_ = npp;

    HINSTANCE pluginInstance = GetModuleHandleW(kPluginModuleName);
    if (!pluginInstance) {
        debugMessage(L"Cannot locate NppAI.dll module handle.");
        return false;
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = &DockPanel::WndProc;
    wc.hInstance = pluginInstance;
    wc.lpszClassName = kWindowClassName;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);

    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        debugMessage(L"RegisterClassW failed for the NppAI docking window.");
        return false;
    }

    hwnd_ = CreateWindowExW(
        WS_EX_CONTROLPARENT,
        kWindowClassName,
        kPanelTitle,
        WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        0, 0, 520, 640,
        npp_,
        nullptr,
        pluginInstance,
        this
    );

    if (!hwnd_) {
        debugMessage(L"CreateWindowExW failed for the NppAI docking window.");
        return false;
    }

    created_ = true;

    // This structure is defined by the official Notepad++ plugin template.
    // dlgID is the index of the FuncItem used to reopen this panel on restore.
    // Do not write rcFloat or iPrevCont: Notepad++ owns those fields.
    DockedWidgetData dockingData{};
    dockingData.hClient = hwnd_;
    dockingData.pszName = kPanelTitle;
    dockingData.dlgID = kShowCommandIndex;
    dockingData.uMask = DWS_DF_CONT_RIGHT;
    dockingData.hIconTab = nullptr;
    dockingData.pszAddInfo = nullptr;
    dockingData.pszModuleName = kPluginModuleName;

    const LRESULT registered = SendMessageW(
        npp_,
        NPPM_DMMREGASDCKDLG,
        0,
        reinterpret_cast<LPARAM>(&dockingData)
    );

    if (!registered) {
        debugMessage(L"NPPM_DMMREGASDCKDLG failed; destroying the unregistered panel.");
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        created_ = false;
        return false;
    }

    registered_ = true;
    debugMessage(L"NppAI docking panel registered successfully.");

    // Initialize WebView2 after the host HWND has been registered.
    // A WebView2 failure must not undo successful Docking Manager registration.
    const std::wstring pagePath = getWebPagePath();
    webInitialized_ = false; // Ready is set only by the asynchronous Controller callback.
    pageReady_ = false;
    webInitErrorShown_ = false;
    const bool requestAccepted = webHost()->Initialize(hwnd_);
    if (requestAccepted) {
        std::error_code pathError;
        if (!pagePath.empty() && std::filesystem::exists(pagePath, pathError)) {
            webHost()->Navigate(pagePath); // Deferred until CoreWebView2 is ready.
        } else {
            webHost()->Close();
            SetWebViewState(false, L"web\\index.html was not found beside NppAI.dll.");
        }
    } else {
        const std::wstring error = webHost()->LastError();
        webHost()->Close();
        SetWebViewState(false, error.empty() ? L"WebView2 initialization request failed; see webview.log." : error);
    }

    return true;
}

void DockPanel::OpenSettings() {
    Show(true);
    settingsPending_ = true;
    if (pageReady_ && webInitialized_) {
        WebViewHost* host = webHostSlot();
        if (host && host->IsReady()) {
            host->PostJson({{"type", "openSettings"}});
            settingsPending_ = false;
        }
    }
}

void DockPanel::OnPageReady() {
    pageReady_ = true;
    if (!settingsPending_ || !webInitialized_)
        return;
    WebViewHost* host = webHostSlot();
    if (host && host->IsReady()) {
        host->PostJson({{"type", "openSettings"}});
        settingsPending_ = false;
    }
}

void DockPanel::SetWebViewState(bool ready, const std::wstring& error) {
    webInitialized_ = ready;
    if (ready) {
        webInitErrorShown_ = false;
        debugMessage(L"WebView2 is ready; waiting for HTML navigation completion.");
        RECT rc{};
        if (hwnd_ && IsWindow(hwnd_)) {
            GetClientRect(hwnd_, &rc);
            webHost()->Resize(rc);
        }
        return;
    }
    if (!error.empty()) {
        OutputDebugStringW(L"[NppAI] WebView2 error: ");
        OutputDebugStringW(error.c_str());
        OutputDebugStringW(L"\r\n");
    }
    if (!webInitErrorShown_ && npp_ && IsWindow(npp_)) {
        webInitErrorShown_ = true;
        const std::wstring message = (error.empty() ? L"WebView2 initialization failed." : error) +
            L"\n\nDetailed log: %LOCALAPPDATA%\\NppAI\\logs\\webview.log";
        MessageBoxW(npp_, message.c_str(), L"NppAI - WebView2", MB_OK | MB_ICONWARNING);
    }
}

void DockPanel::Shutdown() {
    // Keep the host object alive until the plugin is unloaded. WebView2 may
    // still deliver an already-queued asynchronous completion callback; the
    // closing_ flag makes those callbacks harmless without leaving a dangling
    // raw owner pointer in a COM event handler.
    WebViewHost* instance = webHostSlot();
    if (instance)
        instance->Close();
    webInitialized_ = false;
    pageReady_ = false;
    settingsPending_ = false;
}

void DockPanel::Show(bool visible) {
    if (!visible) {
        if (registered_ && hwnd_ && IsWindow(hwnd_)) {
            SendMessageW(npp_, NPPM_DMMHIDE, 0, reinterpret_cast<LPARAM>(hwnd_));
        }
        return;
    }

    if (!registered_ || !hwnd_ || !IsWindow(hwnd_)) {
        if (!Create(g_nppData._nppHandle)) {
            MessageBoxW(
                g_nppData._nppHandle,
                L"NppAI could not create or register its docking panel.\n\nSee the debugger output for details.",
                L"NppAI",
                MB_OK | MB_ICONERROR
            );
            return;
        }
    }

    const LRESULT shown = SendMessageW(
        npp_,
        NPPM_DMMSHOW,
        0,
        reinterpret_cast<LPARAM>(hwnd_)
    );

    if (!shown) {
        MessageBoxW(
            npp_,
            L"Notepad++ could not show the registered NppAI docking panel.",
            L"NppAI",
            MB_OK | MB_ICONERROR
        );
        return;
    }

    SetFocus(hwnd_);

}

LRESULT CALLBACK DockPanel::WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    DockPanel* self = reinterpret_cast<DockPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        self = static_cast<DockPanel*>(create->lpCreateParams);
        if (self) {
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
    }

    if (self)
        return self->HandleMessage(message, wParam, lParam);

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT DockPanel::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_SIZE: {
        RECT rect{};
        GetClientRect(hwnd_, &rect);
        if (webInitialized_)
            webHost()->Resize(rect);
        return 0;
    }

    case WM_NPPAI_WEB_MESSAGE: {
        std::unique_ptr<nlohmann::json> payload(reinterpret_cast<nlohmann::json*>(lParam));
        if (payload && webInitialized_)
            webHost()->PostJson(*payload);
        else if (payload)
            debugMessage(L"Web message reached DockPanel before WebView2 became ready; payload discarded.");
        return 0;
    }

    case WM_NPPAI_STREAM_CHUNK: {
        std::unique_ptr<std::string> text(reinterpret_cast<std::string*>(lParam));
        if (text && webInitialized_)
            webHost()->PostJson({{"type", "chunk"}, {"text", *text}});
        return 0;
    }

    case WM_NPPAI_STREAM_DONE: {
        std::unique_ptr<std::string> text(reinterpret_cast<std::string*>(lParam));
        if (text && webInitialized_)
            webHost()->PostJson({{"type", "done"}, {"ok", wParam != 0}, {"message", *text}});
        return 0;
    }

    case WM_CLOSE:
        Show(false);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_DESTROY:
        Shutdown();
        return 0;


    case WM_NCDESTROY:
    {
        // 保存当前窗口句柄，避免清空成员变量后丢失
        HWND window = hwnd_;

        // 清除窗口关联的用户数据
        if (window)
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);

        // 先完成 Windows 默认销毁处理
        LRESULT result = DefWindowProcW(
            window,
            message,
            wParam,
            lParam
        );

        // 更新 DockPanel 状态
        hwnd_ = nullptr;
        created_ = false;
        registered_ = false;

        return result;
    }

    default:
        return DefWindowProcW(hwnd_, message, wParam, lParam);
    }
}

void DockPanel::PostChunk(const std::string& requestId, std::string text) {
    if (!hwnd_ || !IsWindow(hwnd_)) {
        debugMessage(L"Dropping stream chunk: docking HWND is unavailable.");
        return;
    }
    auto* payload = new (std::nothrow) nlohmann::json{
        {"type", "chunk"}, {"requestId", requestId}, {"text", std::move(text)}
    };
    if (!payload) { debugMessage(L"Cannot allocate stream chunk message."); return; }
    if (!PostMessageW(hwnd_, WM_NPPAI_WEB_MESSAGE, 0, reinterpret_cast<LPARAM>(payload))) {
        delete payload;
        debugMessage(L"PostMessageW failed for stream chunk.");
    }
}

void DockPanel::PostDone(const std::string& requestId, bool ok, std::string message) {
    if (!hwnd_ || !IsWindow(hwnd_)) {
        debugMessage(L"Cannot post request completion: docking HWND is unavailable.");
        return;
    }
    auto* payload = new (std::nothrow) nlohmann::json{
        {"type", "done"}, {"requestId", requestId}, {"ok", ok}, {"message", std::move(message)}
    };
    if (!payload) { debugMessage(L"Cannot allocate request completion message."); return; }
    if (!PostMessageW(hwnd_, WM_NPPAI_WEB_MESSAGE, 0, reinterpret_cast<LPARAM>(payload))) {
        delete payload;
        debugMessage(L"PostMessageW failed for request completion.");
    }
}


void DockPanel::PostWebMessage(nlohmann::json value) {
    if (!hwnd_ || !IsWindow(hwnd_)) {
        debugMessage(L"Cannot post WebView message: docking HWND is unavailable.");
        return;
    }
    auto* payload = new (std::nothrow) nlohmann::json(std::move(value));
    if (!payload) {
        debugMessage(L"Cannot allocate WebView message payload.");
        return;
    }
    if (!PostMessageW(hwnd_, WM_NPPAI_WEB_MESSAGE, 0, reinterpret_cast<LPARAM>(payload))) {
        delete payload;
        debugMessage(L"PostMessageW failed for WebView message.");
    }
}
