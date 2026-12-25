#include "NppAI/AI/SSEParser.h"
#include <nlohmann/json.hpp>
void SSEParser::Feed(const char* d,size_t n){ buffer_.append(d,n); size_t p; while((p=buffer_.find('\n'))!=std::string::npos){ std::string line=buffer_.substr(0,p); buffer_.erase(0,p+1); if(!line.empty()&&line.back()=='\r') line.pop_back(); ParseLine(line); } }
void SSEParser::ParseLine(const std::string& line){ if(line.rfind("data:",0)!=0) return; auto s=line.substr(5); while(!s.empty()&&s.front()==' ') s.erase(s.begin()); if(s=="[DONE]") return; try { auto j=nlohmann::json::parse(s); auto c=j["choices"][0]["delta"].value("content",std::string()); if(!c.empty()&&callback_) callback_(c); } catch(...) {} }
