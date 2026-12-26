#include "NppAI/Config/ConfigManager.h"
#include <shlobj.h>
#include <fstream>
#include <filesystem>
using json = nlohmann::json;
static std::string utf8(const std::wstring& w) { if(w.empty()) return {}; int n=WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),nullptr,0,nullptr,nullptr); std::string s(n,'\0'); WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),s.data(),n,nullptr,nullptr); return s; }
static std::wstring wide(const std::string& s) { if(s.empty()) return {}; int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0); std::wstring w(n,L'\0'); MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),w.data(),n); return w; }
ConfigManager& ConfigManager::Instance(){ static ConfigManager x; return x; }
std::wstring ConfigManager::ConfigPath() const { PWSTR p=nullptr; SHGetKnownFolderPath(FOLDERID_RoamingAppData,0,nullptr,&p); std::wstring d=p? p:L"."; if(p) CoTaskMemFree(p); return d+L"\\NppAI\\models.json"; }
bool ConfigManager::Load(){ try { std::filesystem::path p(ConfigPath()); std::filesystem::create_directories(p.parent_path()); if(!std::filesystem::exists(p)){ { std::lock_guard<std::mutex> l(mutex_); models_.push_back({L"Local model",L"http://127.0.0.1:8000/v1",L"",L"qwen3.8-27b",0.3,8192}); } Save(); return true; } std::ifstream f(p); json j; f>>j; std::vector<ModelConfig> loaded; for(auto& x:j.value("models",json::array())) { ModelConfig m; m.name=wide(x.value("name",std::string("Model"))); m.baseUrl=wide(x.value("base_url",std::string("http://127.0.0.1:8000/v1"))); m.apiKey=wide(x.value("api_key",std::string())); m.model=wide(x.value("model",std::string())); m.temperature=x.value("temperature",0.3); m.maxTokens=x.value("max_tokens",8192); loaded.push_back(m); } { std::lock_guard<std::mutex> l(mutex_); models_=std::move(loaded); active_=j.value("active_model",0); if(active_<0||active_>=(int)models_.size()) active_=0; } return true; } catch(...) { return false; } }
bool ConfigManager::Save() const { std::lock_guard<std::mutex> l(mutex_); try { json j; j["active_model"]=active_; j["models"]=json::array(); for(auto&m:models_) j["models"].push_back({{"name",utf8(m.name)},{"base_url",utf8(m.baseUrl)},{"api_key",utf8(m.apiKey)},{"model",utf8(m.model)},{"temperature",m.temperature},{"max_tokens",m.maxTokens}}); std::filesystem::path p(ConfigPath()); std::filesystem::create_directories(p.parent_path()); std::ofstream f(p); f<<j.dump(2); return !!f; } catch(...) { return false; } }
std::vector<ModelConfig> ConfigManager::Models() const { std::lock_guard<std::mutex> l(mutex_); return models_; }
int ConfigManager::ActiveModel() const { std::lock_guard<std::mutex> l(mutex_); return active_; }
bool ConfigManager::SetActiveModel(int i){ std::lock_guard<std::mutex> l(mutex_); if(i<0||i>=(int)models_.size()) return false; active_=i; return true; }
bool ConfigManager::Upsert(const ModelConfig&m,int i){ std::lock_guard<std::mutex> l(mutex_); if(i<0||i>=(int)models_.size()) models_.push_back(m); else models_[i]=m; return true; }
bool ConfigManager::Remove(int i){
  std::lock_guard<std::mutex> l(mutex_);
  if(i<0||i>=(int)models_.size()) return false;
  models_.erase(models_.begin()+i);
  if(models_.empty()) active_=0;
  else if(active_>i) --active_;
  else if(active_==i && active_>=(int)models_.size()) active_=0;
  return true;
}
