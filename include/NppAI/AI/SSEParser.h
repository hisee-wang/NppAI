#pragma once
#include "../Common.h"
class SSEParser {
public:
  using Callback = std::function<void(const std::string&)>;
  explicit SSEParser(Callback cb) : callback_(std::move(cb)) {}
  void Feed(const char* data, size_t size);
private:
  std::string buffer_;
  Callback callback_;
  void ParseLine(const std::string& line);
};
