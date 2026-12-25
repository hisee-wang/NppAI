
#include "NppAI/Editor/EditorContext.h"
#include "Scintilla.h"

#include <vector>
#include <string>
#include <limits>

//-----------------------------------------------------------------
// 获取指定范围的文本
// Scintilla 新版 API：SCI_GETTEXTRANGEFULL
//-----------------------------------------------------------------
static std::wstring getRange(
    HWND sci,
    Sci_Position start,
    Sci_Position end)
{
    if (!sci || end <= start)
        return {};

    const Sci_Position length = end - start;

    // 防止异常大的文本导致内存分配问题
    if (static_cast<unsigned long long>(length) >
        static_cast<unsigned long long>(std::numeric_limits<int>::max()))
        return {};

    // UTF-8 文本缓冲区
    std::vector<char> buffer(static_cast<size_t>(length) + 1, '\0');

    // 新版 Scintilla 文本范围结构
    Sci_TextRangeFull range{};
    range.chrg.cpMin = start;
    range.chrg.cpMax = end;
    range.lpstrText = buffer.data();

    // 获取文本
    SendMessage(
        sci,
        SCI_GETTEXTRANGEFULL,
        0,
        reinterpret_cast<LPARAM>(&range)
    );

    // UTF-8 转 UTF-16
    const int byteCount = static_cast<int>(length);

    const int wideCount = MultiByteToWideChar(
        CP_UTF8,
        0,
        buffer.data(),
        byteCount,
        nullptr,
        0
    );

    if (wideCount <= 0)
        return {};

    std::wstring result(static_cast<size_t>(wideCount), L'\0');

    const int converted = MultiByteToWideChar(
        CP_UTF8,
        0,
        buffer.data(),
        byteCount,
        result.data(),
        wideCount
    );

    if (converted != wideCount)
        return {};

    return result;
}

//-----------------------------------------------------------------
// 获取当前选中的文本
//-----------------------------------------------------------------
std::wstring EditorContext::SelectedText(HWND sci)
{
    if (!sci)
        return {};

    Sci_Position start = static_cast<Sci_Position>(
        SendMessage(sci, SCI_GETSELECTIONSTART, 0, 0)
    );

    Sci_Position end = static_cast<Sci_Position>(
        SendMessage(sci, SCI_GETSELECTIONEND, 0, 0)
    );

    return getRange(sci, start, end);
}

//-----------------------------------------------------------------
// 获取当前文档全部文本
//-----------------------------------------------------------------
std::wstring EditorContext::CurrentDocument(HWND sci)
{
    if (!sci)
        return {};

    Sci_Position length = static_cast<Sci_Position>(
        SendMessage(sci, SCI_GETLENGTH, 0, 0)
    );

    return getRange(sci, 0, length);
}

//-----------------------------------------------------------------
// 获取当前文件路径
//-----------------------------------------------------------------
std::wstring EditorContext::CurrentFilePath(HWND npp)
{
    if (!npp)
        return {};

    wchar_t buffer[4096]{};

    SendMessage(
        npp,
        NPPM_GETFULLCURRENTPATH,
        0,
        reinterpret_cast<LPARAM>(buffer)
    );

    return buffer;
}
