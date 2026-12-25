#include "NppAI/UI/DockPanel.h"
#include "NppAI/UI/WebViewHost.h"
#include "NppAI/Config/ConfigManager.h"
#include <commctrl.h>
#include <filesystem>
static WebViewHost g_web;
static std::wstring webPath(){ wchar_t m[MAX_PATH]{}; GetModuleFileNameW(nullptr,m,MAX_PATH); std::filesystem::path p(m); return (p.parent_path()/L"plugins"/L"NppAI"/L"web"/L"index.html").wstring(); }
DockPanel& DockPanel::Instance(){ static DockPanel p; return p; }
bool DockPanel::Create(HWND npp){ if(created_)return true; WNDCLASSW wc{}; wc.lpfnWndProc=WndProc; wc.hInstance=GetModuleHandleW(nullptr); wc.lpszClassName=L"NppAI_DockPanel"; wc.hCursor=LoadCursor(nullptr,IDC_ARROW); RegisterClassW(&wc); hwnd_=CreateWindowExW(0,wc.lpszClassName,L"NppAI",WS_CHILD|WS_CLIPCHILDREN,0,0,520,700,npp,nullptr,wc.hInstance,this); if(!hwnd_)return false; created_=true; g_web.Initialize(hwnd_); g_web.Navigate(webPath()); return true; }
void DockPanel::Show(bool v){ if(!hwnd_)return; ShowWindow(hwnd_,v?SW_SHOW:SW_HIDE); if(v) SetFocus(hwnd_); }
LRESULT CALLBACK DockPanel::WndProc(HWND h,UINT m,WPARAM w,LPARAM l){ auto*p=(DockPanel*)GetWindowLongPtrW(h,GWLP_USERDATA); if(m==WM_NCCREATE){p=(DockPanel*)((CREATESTRUCTW*)l)->lpCreateParams; SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)p);} return p?p->HandleMessage(m,w,l):DefWindowProcW(h,m,w,l); }
LRESULT DockPanel::HandleMessage(UINT m,WPARAM w,LPARAM l){ if(m==WM_SIZE){RECT r{};GetClientRect(hwnd_,&r);g_web.Resize(r);return 0;} if(m==WM_NPPAI_STREAM_CHUNK){std::unique_ptr<std::string> s((std::string*)l);nlohmann::json j={{"type","chunk"},{"text",*s}};g_web.PostJson(j);return 0;} if(m==WM_NPPAI_STREAM_DONE){std::unique_ptr<std::string>s((std::string*)l);g_web.PostJson({{"type","done"},{"ok",w!=0},{"message",*s}});return 0;} if(m==WM_CLOSE){Show(false);return 0;} return DefWindowProcW(hwnd_,m,w,l); }
void DockPanel::PostChunk(std::string s){if(hwnd_)PostMessageW(hwnd_,WM_NPPAI_STREAM_CHUNK,0,(LPARAM)new std::string(std::move(s)));}
void DockPanel::PostDone(bool ok,std::string s){if(hwnd_)PostMessageW(hwnd_,WM_NPPAI_STREAM_DONE,ok?1:0,(LPARAM)new std::string(std::move(s)));}
