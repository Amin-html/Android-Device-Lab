#include "logging/Logger.h"
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <iostream>
#include <vector>

namespace adl::logging {
    static std::shared_ptr<spdlog::logger> s_logger;

    void InitLogger() {
        if (s_logger) {
            return;
        }
        try {
            std::vector<spdlog::sink_ptr> sinks;
            sinks.push_back(std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
            // spdlog сам создаёт каталог logs; путь относительный (от рабочей директории)
            sinks.push_back(std::make_shared<spdlog::sinks::basic_file_sink_mt>("logs/app.log", true));

            s_logger = std::make_shared<spdlog::logger>("ADL", sinks.begin(), sinks.end());
            s_logger->set_level(spdlog::level::trace);
            s_logger->flush_on(spdlog::level::info);
            spdlog::register_logger(s_logger);

            s_logger->info("Logger initialized successfully.");
        } catch (const spdlog::spdlog_ex& ex) {
            s_logger.reset();
            std::cerr << "Log initialization failed: " << ex.what() << std::endl;
        }
    }

    std::shared_ptr<spdlog::logger> GetLogger() {
        return s_logger ? s_logger : spdlog::default_logger();
    }
}