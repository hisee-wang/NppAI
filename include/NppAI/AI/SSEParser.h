#pragma once
#include "../Common.h"

class SSEParser {
public:
    using Callback = std::function<void(const std::string&)>;
    explicit SSEParser(Callback cb) : callback_(std::move(cb)) {}

    void Feed(const char* data, size_t size);
    void Finish();

    size_t EventCount() const { return eventCount_; }
    size_t ContentChunkCount() const { return contentChunkCount_; }
    size_t ContentBytes() const { return contentBytes_; }
    size_t ParseErrorCount() const { return parseErrorCount_; }
    bool SawDone() const { return sawDone_; }
    const std::string& LastError() const { return lastError_; }

private:
    std::string buffer_;
    std::string eventData_;
    Callback callback_;
    size_t eventCount_ = 0;
    size_t contentChunkCount_ = 0;
    size_t contentBytes_ = 0;
    size_t parseErrorCount_ = 0;
    bool sawDone_ = false;
    std::string lastError_;

    void ParseLine(const std::string& line);
    void DispatchEvent();
};
