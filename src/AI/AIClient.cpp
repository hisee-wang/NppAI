#include "NppAI/AI/AIClient.h"
#include "NppAI/AI/SSEParser.h"

#include <curl/curl.h>
#include <windows.h>
#include <filesystem>
#include <system_error>
#include <thread>
#include <mutex>
#include <sstream>
#include <iomanip>
#include <cstdio>
#include <cstdint>
#include <chrono>

namespace {
std::mutex g_logMutex;

std::string to8(const std::wstring& value) {
    if (value.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, value.data(), (int)value.size(), nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result((size_t)length, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), (int)value.size(), result.data(), length, nullptr, nullptr);
    return result;
}

void aiLog(const std::string& message) {
    SYSTEMTIME st{}; GetLocalTime(&st);
    char prefix[64]{};
    snprintf(prefix, sizeof(prefix), "[%04u-%02u-%02u %02u:%02u:%02u.%03u] ",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    const std::string line = std::string(prefix) + message + "\r\n";
    OutputDebugStringA(("[NppAI] " + line).c_str());

    wchar_t root[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", root, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    std::filesystem::path dir = std::filesystem::path(root) / L"NppAI" / L"logs";
    std::error_code ec; std::filesystem::create_directories(dir, ec);
    if (ec) return;
    const auto path = (dir / L"ai-client.log").wstring();
    std::lock_guard<std::mutex> lock(g_logMutex);
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0; WriteFile(file, line.data(), (DWORD)line.size(), &written, nullptr);
    CloseHandle(file);
}

std::wstring getCaBundlePath() {
    HMODULE module = GetModuleHandleW(L"NppAI.dll");
    if (!module) return {};
    wchar_t modulePath[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(module, modulePath, MAX_PATH);
    if (!length || length >= MAX_PATH) return {};
    std::filesystem::path path(modulePath);
    path = path.parent_path() / L"cacert.pem";
    std::error_code ec;
    return std::filesystem::is_regular_file(path, ec) && !ec ? path.wstring() : L"";
}

bool configureTls(CURL* curl, std::string& error) {
    const std::wstring widePath = getCaBundlePath();
    if (widePath.empty()) {
        error = "cacert.pem was not found beside NppAI.dll.";
        return false;
    }
    const std::string caPath = to8(widePath);
    CURLcode rc = curl_easy_setopt(curl, CURLOPT_CAINFO, caPath.c_str());
    if (rc != CURLE_OK) { error = curl_easy_strerror(rc); return false; }
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    return true;
}

struct StreamContext {
    SSEParser parser;
    std::atomic_bool* cancel;

    // 接收的原始 SSE 数据字节数
    size_t receivedBytes = 0;

    StreamContext(SSEParser::Callback callback,
                  std::atomic_bool* flag)
        : parser(std::move(callback)),
          cancel(flag) {}
};

size_t streamWrite(char* data, size_t size, size_t count, void* user) {
    auto* context = static_cast<StreamContext*>(user);
    if (size && count > SIZE_MAX / size) return 0;
    const size_t bytes = size * count;
    if (context->cancel && context->cancel->load()) return 0;
    context->receivedBytes += bytes;
    context->parser.Feed(data, bytes);
    return bytes;
}

int progress(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    auto* context = static_cast<StreamContext*>(user);
    return context->cancel && context->cancel->load() ? 1 : 0;
}

std::string endpoint(const ModelConfig& model) {
    std::string base = to8(model.baseUrl);
    while (!base.empty() && base.back() == '/') base.pop_back();
    if (!base.empty()) base += "/chat/completions";
    return base;
}

} // namespace

void AIClient::Start(const ModelConfig& model, std::vector<ChatMessage> messages,
                     std::atomic_bool* cancel, std::string requestId,
                     ChunkCallback chunk, DoneCallback done) {
    std::thread([model, messages = std::move(messages), cancel, requestId = std::move(requestId),
                 chunk = std::move(chunk), done = std::move(done)]() mutable {
        const auto started = std::chrono::steady_clock::now();
        aiLog("Request started; request_id=" + requestId + "; messages=" + std::to_string(messages.size()) + "; stream=true");
        auto finish = [&](bool ok, const std::string& error) {
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started).count();
            aiLog(std::string("Request finished; result=") + (ok ? "success" : "failure") +
                  "; elapsed_ms=" + std::to_string(elapsed) +
                  "; request_id=" + requestId + (error.empty() ? "" : "; error=" + error));
            if (done) done(requestId, ok, error);
        };

        CURL* curl = curl_easy_init();
        if (!curl) { aiLog("curl_easy_init failed"); finish(false, "libcurl initialization failed"); return; }
        std::string tlsError;
        if (!configureTls(curl, tlsError)) {
            curl_easy_cleanup(curl); aiLog("TLS configuration failed: " + tlsError);
            finish(false, tlsError); return;
        }

        nlohmann::json body;
        body["model"] = to8(model.model); body["stream"] = true;
        body["temperature"] = model.temperature; body["max_tokens"] = model.maxTokens;
        body["messages"] = nlohmann::json::array();
        for (const auto& message : messages)
            body["messages"].push_back({{"role", message.role}, {"content", message.content}});
        const std::string payload = body.dump();
        const std::string url = endpoint(model);
        if (url.empty()) { curl_easy_cleanup(curl); finish(false, "API Base URL is empty"); return; }

        curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Content-Type: application/json");
        const std::string key = to8(model.apiKey);
        if (!key.empty()) headers = curl_slist_append(headers, ("Authorization: Bearer " + key).c_str());

        StreamContext context([&](const std::string& text) { if (chunk) chunk(requestId, text); }, cancel);
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, streamWrite);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &context);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &context);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 20L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 600L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

        const CURLcode rc = curl_easy_perform(curl);
        long status = 0; curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        context.parser.Finish();
        curl_off_t downloaded = 0; curl_easy_getinfo(curl, CURLINFO_SIZE_DOWNLOAD_T, &downloaded);
        const bool cancelled = cancel && cancel->load();
        aiLog("HTTP response; request_id=" + requestId + "; status=" + std::to_string(status) +
              "; curl=" + std::string(curl_easy_strerror(rc)) +
              "; received_bytes=" + std::to_string(context.receivedBytes) +
              "; curl_download_bytes=" + std::to_string((long long)downloaded));
        aiLog("SSE summary; request_id=" + requestId + "; events=" + std::to_string(context.parser.EventCount()) +
              "; content_chunks=" + std::to_string(context.parser.ContentChunkCount()) +
              "; content_bytes=" + std::to_string(context.parser.ContentBytes()) +
              "; parse_errors=" + std::to_string(context.parser.ParseErrorCount()) +
              "; done_marker=" + (context.parser.SawDone() ? "yes" : "no"));
        if (!context.parser.LastError().empty()) aiLog("SSE detail; request_id=" + requestId + ": " + context.parser.LastError());

        std::string error;
        bool ok = rc == CURLE_OK && status >= 200 && status < 300 &&
                  context.parser.ContentBytes() > 0 && context.parser.LastError().empty() && !cancelled;
        if (cancelled) error = "Request cancelled.";
        else if (rc != CURLE_OK) error = curl_easy_strerror(rc);
        else if (status == 401 || status == 403) error = "API authentication failed (HTTP " + std::to_string(status) + "). Check the API Key and permissions.";
        else if (status == 429) error = "The API rate limit or quota was exceeded (HTTP 429). Try again later or check your account quota.";
        else if (status >= 500) error = "The AI service returned a server error (HTTP " + std::to_string(status) + "). Try again later.";
        else if (status < 200 || status >= 300) error = "The API returned HTTP " + std::to_string(status) + ".";
        else if (!context.parser.LastError().empty()) error = context.parser.LastError();
        else if (context.parser.ContentBytes() == 0)
            error = "The API request completed but returned no readable assistant content. See ai-client.log.";

        curl_slist_free_all(headers); curl_easy_cleanup(curl);
        finish(ok, error);
    }).detach();
}

void AIClient::TestConnection(const ModelConfig& model, std::function<void(bool, const std::string&)> done) {
    // Keep the existing non-streaming test path. It intentionally uses the same
    // TLS bundle configuration as Start().
    std::thread([model, done = std::move(done)]() mutable {
        CURL* curl = curl_easy_init();
        if (!curl) { if (done) done(false, "libcurl initialization failed"); return; }
        std::string tlsError;
        if (!configureTls(curl, tlsError)) { curl_easy_cleanup(curl); if (done) done(false, tlsError); return; }
        const std::string url = endpoint(model);
        if (url.empty()) { curl_easy_cleanup(curl); if (done) done(false, "API Base URL is empty"); return; }
        nlohmann::json request = {{"model", to8(model.model)}, {"stream", false}, {"temperature", 0},
            {"max_tokens", 8}, {"messages", nlohmann::json::array({
                nlohmann::json{{"role", "user"}, {"content", "Reply with OK."}}})}};
        const std::string payload = request.dump();
        const std::string key = to8(model.apiKey);
        curl_slist* headers = nullptr; headers = curl_slist_append(headers, "Content-Type: application/json");
        if (!key.empty()) headers = curl_slist_append(headers, ("Authorization: Bearer " + key).c_str());
        std::string response;
        auto writer = [](char* data, size_t size, size_t count, void* user)->size_t {
            const size_t bytes = size * count; static_cast<std::string*>(user)->append(data, bytes); return bytes;
        };
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str()); curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str()); curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writer);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response); curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 45L); curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        const CURLcode rc = curl_easy_perform(curl); long status = 0; curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        bool ok = rc == CURLE_OK && status >= 200 && status < 300;
        std::string message = ok ? "Connection successful. Model responded successfully." :
            (rc != CURLE_OK ? curl_easy_strerror(rc) : "HTTP " + std::to_string(status));
        aiLog("Connection test; http_status=" + std::to_string(status) + "; curl=" + curl_easy_strerror(rc));
        curl_slist_free_all(headers); curl_easy_cleanup(curl); if (done) done(ok, message);
    }).detach();
}
