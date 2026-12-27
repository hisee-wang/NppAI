#pragma once

#include "../Common.h"
#include "../Config/ConfigManager.h"

struct ChatMessage {
    std::string role;
    std::string content;
};

class AIClient {
public:
    using ChunkCallback = std::function<void(const std::string&, const std::string&)>;
    using DoneCallback = std::function<void(const std::string&, bool, const std::string&)>;

    static void Start(const ModelConfig& model,
                      std::vector<ChatMessage> messages,
                      std::atomic_bool* cancel,
                      std::string requestId,
                      ChunkCallback chunk,
                      DoneCallback done);

    static void TestConnection(const ModelConfig& model, std::function<void(bool, const std::string&)> done);
};
