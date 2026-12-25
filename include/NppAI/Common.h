#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>
#include <atomic>
#include <memory>
#include <mutex>
#include <functional>
#include <nlohmann/json.hpp>

constexpr UINT WM_NPPAI_WEB_MESSAGE = WM_APP + 410;
constexpr UINT WM_NPPAI_STREAM_CHUNK = WM_APP + 411;
constexpr UINT WM_NPPAI_STREAM_DONE = WM_APP + 412;
constexpr UINT WM_NPPAI_STREAM_ERROR = WM_APP + 413;
