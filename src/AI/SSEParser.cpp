#include "NppAI/AI/SSEParser.h"
#include <nlohmann/json.hpp>

void SSEParser::Feed(const char* data, size_t size) {
    if (!data || size == 0) return;
    buffer_.append(data, size);
    size_t pos = 0;
    while ((pos = buffer_.find('\n')) != std::string::npos) {
        std::string line = buffer_.substr(0, pos);
        buffer_.erase(0, pos + 1);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        ParseLine(line);
    }
}

void SSEParser::Finish() {
    // A server/proxy may close without a final newline or blank SSE separator.
    if (!buffer_.empty()) {
        std::string line = std::move(buffer_);
        buffer_.clear();
        if (!line.empty() && line.back() == '\r') line.pop_back();
        ParseLine(line);
    }
    DispatchEvent();
}

void SSEParser::ParseLine(const std::string& line) {
    if (line.empty()) {
        DispatchEvent();
        return;
    }
    if (line[0] == ':') return; // SSE comment/keep-alive.
    if (line.rfind("data:", 0) != 0) return;

    std::string value = line.substr(5);
    if (!value.empty() && value.front() == ' ') value.erase(value.begin());
    if (!eventData_.empty()) eventData_.push_back('\n');
    eventData_ += value;
}

void SSEParser::DispatchEvent() {
    if (eventData_.empty()) return;
    std::string data = std::move(eventData_);
    eventData_.clear();
    ++eventCount_;

    if (data == "[DONE]") {
        sawDone_ = true;
        return;
    }

    try {
        const auto json = nlohmann::json::parse(data);
        if (json.contains("error")) {
            lastError_ = json["error"].is_string()
                ? json["error"].get<std::string>()
                : json["error"].dump();
            return;
        }
        if (!json.contains("choices") || !json["choices"].is_array() || json["choices"].empty())
            return; // Valid non-content event (e.g. usage metadata).

        const auto& choice = json["choices"][0];
        if (choice.contains("delta") && choice["delta"].is_object()) {
            const auto& delta = choice["delta"];
            if (delta.contains("content") && delta["content"].is_string()) {
                const std::string content = delta["content"].get<std::string>();
                if (!content.empty() && callback_) {
                    callback_(content);
                    ++contentChunkCount_;
                    contentBytes_ += content.size();
                }
            }
        }
        // Some OpenAI-compatible endpoints send a final message instead of delta.
        else if (choice.contains("message") && choice["message"].is_object()) {
            const auto& message = choice["message"];
            if (message.contains("content") && message["content"].is_string()) {
                const std::string content = message["content"].get<std::string>();
                if (!content.empty() && callback_) {
                    callback_(content);
                    ++contentChunkCount_;
                    contentBytes_ += content.size();
                }
            }
        }
    } catch (const std::exception& e) {
        ++parseErrorCount_;
        lastError_ = std::string("SSE JSON parse error: ") + e.what();
    } catch (...) {
        ++parseErrorCount_;
        lastError_ = "SSE JSON parse error: unknown exception";
    }
}
