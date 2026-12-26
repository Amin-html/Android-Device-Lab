#pragma once
#include <QMainWindow>
#include <QStringList>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>

#include "core/AppConfig.h"
#include "gui/Backend.h"
#include "performance/PerformanceMonitor.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTableWidget;
class QTimer;

namespace adl::gui {

// Потокобезопасный буфер строк журнала: пишут рабочие потоки, читает GUI по таймеру.
struct LogBuffer {
    std::mutex mutex;
    std::deque<std::string> lines;
};

class Sparkline;

class MainWindow : public QMainWindow {
public:
    MainWindow(std::filesystem::path appDir, core::AppConfig config,
               std::shared_ptr<LogBuffer> log);

private:
    QWidget* BuildDashboard();
    QWidget* BuildEmulator();
    QWidget* BuildDiagnostics();
    QWidget* BuildSettings();
    QWidget* BuildLauncher();
    QWidget* BuildPerformance();
    QWidget* BuildLogs();
    QWidget* BuildAbout();

    Context MakeContext() const;
    void SaveConfig();
    void Refresh();
    void Apply(const Snapshot& snapshot);
    void RunAction(const QString& title, std::function<ActionResult()> action, bool refreshAfter);
    void SamplePerformance();
    void DrainLog();
    void FillApps();
    QString SelectedPackage() const;
    void StopInstanceAction(bool force);
    QPushButton* Button(const QString& text, std::function<void()> onClick, bool accent = false);

    std::filesystem::path m_appDir;
    core::AppConfig m_config;
    std::shared_ptr<LogBuffer> m_log;
    Snapshot m_snapshot;
    std::shared_ptr<performance::PerformanceMonitor> m_monitor;
    bool m_refreshing = false;
    bool m_sampling = false;
    bool m_acting = false;
    QList<QPushButton*> m_actionButtons;

    QListWidget* m_nav = nullptr;
    QStackedWidget* m_pages = nullptr;
    QComboBox* m_instanceBox = nullptr;
    QLabel* m_emulatorCard = nullptr;
    QLabel* m_androidCard = nullptr;
    QLabel* m_adbCard = nullptr;
    QLabel* m_cpuCard = nullptr;
    QLabel* m_ramCard = nullptr;
    QLabel* m_problems = nullptr;
    QTableWidget* m_instances = nullptr;
    QLineEdit* m_adbPath = nullptr;
    QTableWidget* m_diag = nullptr;
    QLabel* m_warnings = nullptr;
    QTableWidget* m_current = nullptr;
    QSpinBox* m_width = nullptr;
    QSpinBox* m_height = nullptr;
    QSpinBox* m_dpi = nullptr;
    QComboBox* m_rotation = nullptr;
    QSpinBox* m_cpus = nullptr;
    QSpinBox* m_ram = nullptr;
    QSpinBox* m_fps = nullptr;
    QLabel* m_plan = nullptr;
    QLineEdit* m_search = nullptr;
    QTableWidget* m_appsTable = nullptr;
    QLabel* m_appsStatus = nullptr;
    QLabel* m_perf[6] = {};
    Sparkline* m_cpuGraph = nullptr;
    Sparkline* m_ramGraph = nullptr;
    QPlainTextEdit* m_logView = nullptr;
};

}  // namespace adl::gui
