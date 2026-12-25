#include "NppAI/Editor/EditorContext.h"
#include "Scintilla.h"
#include <vector>
static std::wstring getRange(HWND sci, Sci_Position start, Sci_Position end){ if(!sci||end<=start)return{}; std::vector<char> b((size_t)(end-start)+1); Sci_TextRange tr{}; tr.chrg.cpMin=start; tr.chrg.cpMax=end; tr.lpstrText=b.data(); SendMessage(sci,SCI_GETTEXTRANGE,0,(LPARAM)&tr); int n=(int)strlen(b.data()); int wn=MultiByteToWideChar(CP_UTF8,0,b.data(),n,nullptr,0); std::wstring w(wn,L'\0'); if(wn)MultiByteToWideChar(CP_UTF8,0,b.data(),n,w.data(),wn); return w; }
std::wstring EditorContext::SelectedText(HWND s){ Sci_Position a=(Sci_Position)SendMessage(s,SCI_GETSELECTIONSTART,0,0),b=(Sci_Position)SendMessage(s,SCI_GETSELECTIONEND,0,0); return getRange(s,a,b); }
std::wstring EditorContext::CurrentDocument(HWND s){ Sci_Position n=(Sci_Position)SendMessage(s,SCI_GETLENGTH,0,0); return getRange(s,0,n); }
std::wstring EditorContext::CurrentFilePath(HWND npp){ wchar_t b[4096]{}; SendMessage(npp,NPPM_GETFULLCURRENTPATH,0,(LPARAM)b); return b; }
