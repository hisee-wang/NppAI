#include "NppAI/AI/AIClient.h"
#include "NppAI/AI/SSEParser.h"
#include <curl/curl.h>
#include <thread>
static std::string to8(const std::wstring&w){ if(w.empty())return{}; int n=WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),nullptr,0,nullptr,nullptr); std::string s(n,'\0'); WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),s.data(),n,nullptr,nullptr); return s; }
struct Ctx { SSEParser parser; std::atomic_bool* cancel; Ctx(AIClient::ChunkCallback cb,std::atomic_bool*c):parser(std::move(cb)),cancel(c){} };
static size_t writeCb(char* p,size_t a,size_t b,void* u){ auto*c=(Ctx*)u; size_t n=a*b; if(c->cancel&&c->cancel->load()) return 0; c->parser.Feed(p,n); return n; }
static int progress(void* u,curl_off_t,curl_off_t,curl_off_t,curl_off_t){ auto*c=(Ctx*)u; return c->cancel&&c->cancel->load()?1:0; }
void AIClient::Start(const ModelConfig&m,std::vector<ChatMessage> msgs,std::atomic_bool* cancel,ChunkCallback chunk,DoneCallback done){ std::thread([m,msgs=std::move(msgs),cancel,chunk=std::move(chunk),done=std::move(done)]() mutable { CURL* c=curl_easy_init(); if(!c){done(false,"curl initialization failed");return;} nlohmann::json body; body["model"]=to8(m.model); body["stream"]=true; body["temperature"]=m.temperature; body["max_tokens"]=m.maxTokens; body["messages"]=nlohmann::json::array(); for(auto&x:msgs) body["messages"].push_back({{"role",x.role},{"content",x.content}}); std::string payload=body.dump(); std::string url=to8(m.baseUrl); while(!url.empty()&&url.back()=='/')url.pop_back(); url+="/chat/completions"; struct curl_slist* h=nullptr; h=curl_slist_append(h,"Content-Type: application/json"); std::string key=to8(m.apiKey); if(!key.empty()) h=curl_slist_append(h,("Authorization: Bearer "+key).c_str()); Ctx ctx(chunk,cancel); curl_easy_setopt(c,CURLOPT_URL,url.c_str()); curl_easy_setopt(c,CURLOPT_HTTPHEADER,h); curl_easy_setopt(c,CURLOPT_POSTFIELDS,payload.c_str()); curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,writeCb); curl_easy_setopt(c,CURLOPT_WRITEDATA,&ctx); curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,progress); curl_easy_setopt(c,CURLOPT_XFERINFODATA,&ctx); curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L); curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,20L); curl_easy_setopt(c,CURLOPT_TIMEOUT,600L); curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,1L); CURLcode rc=curl_easy_perform(c); long status=0; curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status); std::string err; if(rc!=CURLE_OK) err=curl_easy_strerror(rc); else if(status<200||status>=300) err="HTTP status "+std::to_string(status); curl_slist_free_all(h); curl_easy_cleanup(c); done(rc==CURLE_OK&&status>=200&&status<300,err); }).detach(); }


namespace {
static size_t testWriteCb(char* data, size_t size, size_t count, void* user) {
    const size_t bytes = size * count;
    static_cast<std::string*>(user)->append(data, bytes);
    return bytes;
}
}

void AIClient::TestConnection(const ModelConfig& model, DoneCallback done) {
    std::thread([model, done = std::move(done)]() mutable {
        CURL* curl = curl_easy_init();
        if (!curl) {
            done(false, "libcurl initialization failed");
            return;
        }

        std::string base = to8(model.baseUrl);
        while (!base.empty() && base.back() == '/') base.pop_back();
        if (base.empty()) {
            curl_easy_cleanup(curl);
            done(false, "API Base URL is empty");
            return;
        }
        const std::string url = base + "/chat/completions";
        nlohmann::json request = {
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
        struct curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Content-Type: application/json");
        if (!key.empty()) {
            const std::string auth = "Authorization: Bearer " + key;
            headers = curl_slist_append(headers, auth.c_str());
        }

        std::string response;
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, testWriteCb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 45L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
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
                const auto body = nlohmann::json::parse(response);
                if (body.contains("error")) {
                    if (body["error"].is_string()) message += ": " + body["error"].get<std::string>();
                    else if (body["error"].is_object() && body["error"].contains("message"))
                        message += ": " + body["error"]["message"].get<std::string>();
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
