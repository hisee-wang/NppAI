#pragma once
#include "../Common.h"
struct ModelConfig {
  std::wstring name;
  std::wstring baseUrl;
  std::wstring apiKey;
  std::wstring model;
  double temperature = 0.3;
  int maxTokens = 8192;
};
class ConfigManager {
public:
  static ConfigManager& Instance();
  bool Load();
  bool Save() const;
  std::vector<ModelConfig> Models() const;
  int ActiveModel() const;
  bool SetActiveModel(int index);
  bool Upsert(const ModelConfig& model, int index = -1);
  bool Remove(int index);
  std::wstring ConfigPath() const;
private:
  mutable std::mutex mutex_;
  std::vector<ModelConfig> models_;
  int active_ = 0;
};
