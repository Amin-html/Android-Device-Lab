#pragma once
#include <spdlog/spdlog.h>
#include <memory>

namespace adl::logging {
    void InitLogger();
    std::shared_ptr<spdlog::logger> GetLogger();
}