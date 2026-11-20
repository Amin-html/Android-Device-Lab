#include "logging/Logger.h"
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <vector>

namespace adl::logging {
    static std::shared_ptr<spdlog::logger> s_logger;

    void InitLogger() {
        try {
            // Создаем папку logs, если её нет (средствами C++ или просто предполагаем)
            std::vector<spdlog::sink_ptr> sinks;
            sinks.push_back(std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
            // Файл будет создан в директории запуска
            sinks.push_back(std::make_shared<spdlog::sinks::basic_file_sink_mt>("logs/app.log", true));
            
            s_logger = std::make_shared<spdlog::logger>("ADL", sinks.begin(), sinks.end());
            s_logger->set_level(spdlog::level::trace);
            s_logger->flush_on(spdlog::level::info);
            spdlog::register_logger(s_logger);
            
            spdlog::info("Logger initialized successfully.");
        } catch (const spdlog::spdlog_ex& ex) {
            std::cerr << "Log initialization failed: " << ex.what() << std::endl;
        }
    }

    std::shared_ptr<spdlog::logger> GetLogger() {
        return s_logger ? s_logger : spdlog::default_logger();
    }
}