#include "NppAI/AI/AIClient.h"
#include "NppAI/AI/SSEParser.h"

#include <curl/curl.h>
#include <windows.h>
#include <filesystem>
#include <system_error>
#include <thread>

namespace {

std::string to8(const std::wstring& value) {
    if (value.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, value.data(),
        static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
        result.data(), length, nullptr, nullptr);
    return result;
}

// Resolve cacert.pem relative to this DLL, not the process working directory.
// This works regardless of whether Notepad++ was started from Explorer,
// a shortcut, or a command prompt with a different current directory.
std::wstring getCaBundlePath() {
    // The plugin's deployed module name is fixed by CMake/deploy.ps1.
    HMODULE module = GetModuleHandleW(L"NppAI.dll");
    if (!module) return {};

    wchar_t modulePath[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(module, modulePath, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return {};

    std::filesystem::path caPath(modulePath);
    caPath = caPath.parent_path() / L"cacert.pem";

    std::error_code ec;
    if (!std::filesystem::is_regular_file(caPath, ec) || ec) return {};
    return caPath.wstring();
}

bool configureTls(CURL* curl, std::string& error) {
    const std::wstring widePath = getCaBundlePath();
    if (widePath.empty()) {
        error = "CA certificate bundle cacert.pem was not found beside NppAI.dll. "
                "Please reinstall the plugin package.";
        return false;
    }

    const std::string caPath = to8(widePath);
    if (caPath.empty()) {
        error = "Could not convert cacert.pem path to UTF-8.";
        return false;
    }

    CURLcode rc = curl_easy_setopt(curl, CURLOPT_CAINFO, caPath.c_str());
    if (rc != CURLE_OK) {
        error = std::string("Could not configure CA certificate: ") + curl_easy_strerror(rc);
        return false;
    }
    rc = curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    if (rc != CURLE_OK) {
        error = std::string("Could not enable SSL peer verification: ") + curl_easy_strerror(rc);
        return false;
    }
    rc = curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    if (rc != CURLE_OK) {
        error = std::string("Could not enable SSL hostname verification: ") + curl_easy_strerror(rc);
        return false;
    }
    return true;
}

struct StreamContext {
    SSEParser parser;
    std::atomic_bool* cancel;
    StreamContext(AIClient::ChunkCallback callback, std::atomic_bool* flag)
        : parser(std::move(callback)), cancel(flag) {}
};

size_t streamWrite(char* data, size_t size, size_t count, void* user) {
    auto* context = static_cast<StreamContext*>(user);
    const size_t bytes = size * count;
    if (context->cancel && context->cancel->load()) return 0;
    context->parser.Feed(data, bytes);
    return bytes;
}

int progress(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    auto* context = static_cast<StreamContext*>(user);
    return context->cancel && context->cancel->load() ? 1 : 0;
}

size_t testWrite(char* data, size_t size, size_t count, void* user) {
    const size_t bytes = size * count;
    static_cast<std::string*>(user)->append(data, bytes);
    return bytes;
}

std::string endpoint(const ModelConfig& model) {
    std::string base = to8(model.baseUrl);
    while (!base.empty() && base.back() == '/') base.pop_back();
    if (!base.empty()) base += "/chat/completions";
    return base;
}

} // namespace

void AIClient::Start(const ModelConfig& model,
                     std::vector<ChatMessage> messages,
                     std::atomic_bool* cancel,
                     ChunkCallback chunk,
                     DoneCallback done) {
    std::thread([model, messages = std::move(messages), cancel,
                 chunk = std::move(chunk), done = std::move(done)]() mutable {
        CURL* curl = curl_easy_init();
        if (!curl) {
            done(false, "libcurl initialization failed");
            return;
        }

        std::string tlsError;
        if (!configureTls(curl, tlsError)) {
            curl_easy_cleanup(curl);
            done(false, tlsError);
            return;
        }

        nlohmann::json body;
        body["model"] = to8(model.model);
        body["stream"] = true;
        body["temperature"] = model.temperature;
        body["max_tokens"] = model.maxTokens;
        body["messages"] = nlohmann::json::array();
        for (const auto& message : messages) {
            body["messages"].push_back({{"role", message.role}, {"content", message.content}});
        }

        const std::string payload = body.dump();
        const std::string url = endpoint(model);
        if (url.empty()) {
            curl_easy_cleanup(curl);
            done(false, "API Base URL is empty");
            return;
        }

        curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Content-Type: application/json");
        const std::string key = to8(model.apiKey);
        if (!key.empty()) {
            const std::string authorization = "Authorization: Bearer " + key;
            headers = curl_slist_append(headers, authorization.c_str());
        }

        StreamContext context(chunk, cancel);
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
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);

        std::string error;
        if (rc != CURLE_OK) error = curl_easy_strerror(rc);
        else if (status < 200 || status >= 300) error = "HTTP status " + std::to_string(status);

        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        done(rc == CURLE_OK && status >= 200 && status < 300, error);
    }).detach();
}

void AIClient::TestConnection(const ModelConfig& model, DoneCallback done) {
    std::thread([model, done = std::move(done)]() mutable {
        CURL* curl = curl_easy_init();
        if (!curl) {
            done(false, "libcurl initialization failed");
            return;
        }

        std::string tlsError;
        if (!configureTls(curl, tlsError)) {
            curl_easy_cleanup(curl);
            done(false, tlsError);
            return;
        }

        const std::string url = endpoint(model);
        if (url.empty()) {
            curl_easy_cleanup(curl);
            done(false, "API Base URL is empty");
            return;
        }

        const nlohmann::json request = {
            {"model", to8(model.model)},
            {"stream", false},
            {"temperature", 0},
            {"max_tokens", 8},
            {"messages", nlohmann::json::array({
                nlohmann::json{{"role", "user"}, {"content", "Reply with OK."}}
            })}
        };
        const std::string payload = request.dump();
        const std::string key = to8(model.apiKey);
        curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Content-Type: application/json");
        if (!key.empty()) {
            const std::string authorization = "Authorization: Bearer " + key;
            headers = curl_slist_append(headers, authorization.c_str());
        }

        std::string response;
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, testWrite);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 45L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

        const CURLcode rc = curl_easy_perform(curl);
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);

        std::string message;
        bool ok = false;
        if (rc != CURLE_OK) {
            message = curl_easy_strerror(rc);
        } else if (status < 200 || status >= 300) {
            message = "HTTP " + std::to_string(status);
            try {
                const auto responseJson = nlohmann::json::parse(response);
                if (responseJson.contains("error")) {
                    if (responseJson["error"].is_string()) {
                        message += ": " + responseJson["error"].get<std::string>();
                    } else if (responseJson["error"].is_object() &&
                               responseJson["error"].contains("message")) {
                        message += ": " + responseJson["error"]["message"].get<std::string>();
                    }
                }
            } catch (...) {
                if (!response.empty()) message += ": " + response.substr(0, 500);
            }
        } else {
            ok = true;
            message = "Connection successful. Model responded successfully.";
        }

        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        done(ok, message);
    }).detach();
}
