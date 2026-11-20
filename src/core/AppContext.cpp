#include "core/AppContext.h"
#include "logging/Logger.h"

namespace adl::core {
    AppContext& AppContext::Instance() {
        static AppContext instance;
        return instance;
    }

    void AppContext::Initialize() {
        auto logger = logging::GetLogger();
        logger->info("Initializing AppContext...");
        // Здесь позже будет загрузка JSON конфигурации (nlohmann/json)
    }

    std::string AppContext::GetVersion() const {
        return m_version;
    }
}