#pragma once

#include "../Common.h"

class DockPanel {
public:
    static DockPanel& Instance();

    // Create the child HWND and register it with Notepad++ Docking Manager.
    bool Create(HWND npp);

    // Show/hide must go through Notepad++ Docking Manager after registration.
    void Show(bool visible = true);
    void OpenSettings();
    void OnPageReady();
    void Shutdown();

    HWND Handle() const { return hwnd_; }
    bool IsRegistered() const { return registered_; }

    void PostChunk(const std::string& requestId, std::string text);
    void PostDone(const std::string& requestId, bool ok, std::string message);
    void PostWebMessage(nlohmann::json value);
    void SetWebViewState(bool ready, const std::wstring& error = L"");

private:
    DockPanel() = default;
    DockPanel(const DockPanel&) = delete;
    DockPanel& operator=(const DockPanel&) = delete;

    HWND npp_ = nullptr;
    HWND hwnd_ = nullptr;
    bool created_ = false;
    bool registered_ = false;
    bool webInitialized_ = false;
    bool webInitErrorShown_ = false;
    bool pageReady_ = false;
    bool settingsPending_ = false;

    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT HandleMessage(UINT, WPARAM, LPARAM);
};
