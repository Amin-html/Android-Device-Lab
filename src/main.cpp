#include <QApplication>
#include <QDir>
#include <memory>
#include <mutex>

#include <spdlog/sinks/callback_sink.h>

#include "core/AppConfig.h"
#include "core/AppContext.h"
#include "gui/MainWindow.h"
#include "logging/Logger.h"

namespace {

const char* const kStyle = R"(
QWidget { background: #16181d; color: #e6e9ef; font-family: "Segoe UI"; font-size: 10pt; }
QLabel { background: transparent; }
QLabel#heading { font-size: 18pt; font-weight: 600; }
QLabel#note { color: #8b93a1; }
QLabel#value { font-size: 16pt; font-weight: 600; color: #22d3ee; }
QFrame#card { background: #1f232b; border: 1px solid #2a2f38; border-radius: 10px; }
QFrame#card:hover { border-color: #22d3ee; }
QListWidget#sidebar { background: #111317; border: none; padding-top: 12px; outline: 0; }
QListWidget#sidebar::item { padding: 11px 16px; border-left: 3px solid transparent; }
QListWidget#sidebar::item:hover { background: #1f232b; }
QListWidget#sidebar::item:selected { background: #1f232b; color: #22d3ee; border-left: 3px solid #22d3ee; }
QPushButton { background: #252a33; border: 1px solid #343b47; border-radius: 6px; padding: 7px 16px; }
QPushButton:hover { border-color: #22d3ee; }
QPushButton:pressed { background: #1b1f26; }
QPushButton:disabled { color: #5c6370; }
QPushButton#accent { background: #0e7490; border-color: #22d3ee; }
QLineEdit, QSpinBox, QComboBox, QPlainTextEdit, QTableWidget {
    background: #1b1e25; border: 1px solid #2a2f38; border-radius: 6px; selection-background-color: #155e75; }
QLineEdit, QSpinBox, QComboBox { padding: 5px 8px; }
QHeaderView::section { background: #1f232b; color: #8b93a1; border: none; padding: 7px; }
)";

}  // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setStyle("Fusion");
    app.setStyleSheet(kStyle);

    // Логи и настройки лежат рядом с программой (portable), а не в случайной текущей папке.
    const QString dir = QCoreApplication::applicationDirPath();
    QDir::setCurrent(dir);
    const std::filesystem::path appDir(dir.toStdU16String());

    adl::logging::InitLogger();
    auto logger = adl::logging::GetLogger();
    auto buffer = std::make_shared<adl::gui::LogBuffer>();
    auto sink = std::make_shared<spdlog::sinks::callback_sink_mt>([buffer](const spdlog::details::log_msg& m) {
        const std::string text(m.payload.data(), m.payload.size());
        const auto level = spdlog::level::to_string_view(m.level);
        std::lock_guard lock(buffer->mutex);
        buffer->lines.push_back("[" + std::string(level.data(), level.size()) + "] " + text);
        if (buffer->lines.size() > 2000) {
            buffer->lines.pop_front();
        }
    });
    sink->set_level(spdlog::level::info);
    logger->sinks().push_back(sink);  // до запуска рабочих потоков

    logger->info("Starting Android Device Lab...");
    adl::core::AppContext::Instance().Initialize();

    const auto loaded = adl::core::LoadAppConfig(appDir / "config" / "settings.json");
    if (!loaded.error.empty()) {
        logger->warn("{}", loaded.error);
    }

    adl::gui::MainWindow window(appDir, loaded.config, buffer);
    window.show();
    return app.exec();
}
