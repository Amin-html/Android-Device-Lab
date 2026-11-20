#pragma once
#include <string>
#include <nlohmann/json.hpp>

namespace adl::core {
    class AppContext {
    public:
        static AppContext& Instance();
        
        void Initialize();
        std::string GetVersion() const;

    private:
        AppContext() = default;
        std::string m_version = "1.0.0";
    };
}