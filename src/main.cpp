#include <QApplication>
#include <QMainWindow>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>
#include "logging/Logger.h"
#include "core/AppContext.h"

int main(int argc, char *argv[]) {
    // 1. Инициализация логгера (до запуска Qt)
    adl::logging::InitLogger();
    auto logger = adl::logging::GetLogger();
    logger->info("Starting Android Device Lab...");

    // 2. Инициализация контекста
    adl::core::AppContext::Instance().Initialize();

    // 3. Запуск Qt приложения
    QApplication app(argc, argv);
    
    QMainWindow window;
    window.setWindowTitle("Android Device Lab - Preview");
    window.resize(800, 600);

    // Временный виджет для проверки работоспособности
    QWidget *centralWidget = new QWidget(&window);
    QVBoxLayout *layout = new QVBoxLayout(centralWidget);
    QLabel *label = new QLabel("Android Device Lab UI is initializing...", centralWidget);
    layout->addWidget(label);
    window.setCentralWidget(centralWidget);

    window.show();
    logger->info("Qt Application window shown.");

    return app.exec();
}