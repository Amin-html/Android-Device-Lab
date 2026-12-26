#include "gui/MainWindow.h"

#include <QComboBox>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include "launcher/GameLauncher.h"
#include "logging/Logger.h"

namespace adl::gui {

// Простой график последних значений 0..100 %.
class Sparkline : public QWidget {
public:
    explicit Sparkline(QWidget* parent = nullptr) : QWidget(parent) { setMinimumHeight(120); }
    void Add(double value) {
        m_values.push_back(value);
        if (m_values.size() > 60) {
            m_values.pop_front();
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor("#2a2f38"));
        for (int i = 0; i <= 4; ++i) {
            const int y = 1 + (height() - 3) * i / 4;
            p.drawLine(0, y, width(), y);
        }
        if (m_values.size() < 2) {
            return;
        }
        QPainterPath path;
        for (std::size_t i = 0; i < m_values.size(); ++i) {
            const double x = width() * static_cast<double>(i) / 59.0;
            const double y = 1 + (height() - 3) * (1.0 - qBound(0.0, m_values[i], 100.0) / 100.0);
            i == 0 ? path.moveTo(x, y) : path.lineTo(x, y);
        }
        p.setPen(QPen(QColor("#22d3ee"), 2));
        p.drawPath(path);
    }

private:
    std::deque<double> m_values;
};

namespace {

QString Q(const std::string& s) { return QString::fromStdString(s); }

QLabel* Heading(const QString& text) {
    auto* label = new QLabel(text);
    label->setObjectName("heading");
    return label;
}

QLabel* Note(const QString& text = {}) {
    auto* label = new QLabel(text);
    label->setObjectName("note");
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    return label;
}

// Карточка: заголовок и крупное значение; возвращает метку значения.
QLabel* Card(QGridLayout* grid, int row, int column, const QString& title) {
    auto* frame = new QFrame;
    frame->setObjectName("card");
    auto* layout = new QVBoxLayout(frame);
    auto* caption = new QLabel(title);
    caption->setObjectName("note");
    auto* value = new QLabel(QStringLiteral("—"));
    value->setObjectName("value");
    value->setWordWrap(true);
    value->setTextFormat(Qt::PlainText);
    layout->addWidget(caption);
    layout->addWidget(value);
    layout->addStretch();
    grid->addWidget(frame, row, column);
    return value;
}

QTableWidget* Table(const QStringList& headers) {
    auto* table = new QTableWidget(0, headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    return table;
}

void AddRow(QTableWidget* table, const QStringList& cells) {
    const int row = table->rowCount();
    table->insertRow(row);
    for (int i = 0; i < cells.size(); ++i) {
        auto* item = new QTableWidgetItem(cells[i]);
        item->setToolTip(cells[i]);
        table->setItem(row, i, item);
    }
}

// 0 = «не менять».
QSpinBox* OptionalSpin(int maximum) {
    auto* spin = new QSpinBox;
    spin->setRange(0, maximum);
    spin->setSpecialValueText(QStringLiteral("не менять"));
    return spin;
}

QWidget* Page(const QString& title, QVBoxLayout*& layout) {
    auto* content = new QWidget;
    layout = new QVBoxLayout(content);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);
    layout->addWidget(Heading(title));
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    return scroll;
}

template <typename T>
void Watch(QObject* owner, QFuture<T> future, std::function<void(const T&)> done) {
    auto* watcher = new QFutureWatcher<T>(owner);
    QObject::connect(watcher, &QFutureWatcher<T>::finished, owner, [watcher, done] {
        done(watcher->result());
        watcher->deleteLater();
    });
    watcher->setFuture(future);
}

QString Percent(const performance::Metric& m) {
    return m.value ? QString::number(*m.value, 'f', 1) + " %" : QStringLiteral("недоступно");
}

}  // namespace

MainWindow::MainWindow(std::filesystem::path appDir, core::AppConfig config,
                       std::shared_ptr<LogBuffer> log)
    : m_appDir(std::move(appDir)),
      m_config(std::move(config)),
      m_log(std::move(log)),
      m_monitor(std::make_shared<performance::PerformanceMonitor>()) {
    setWindowTitle(QStringLiteral("Android Device Lab"));
    resize(1180, 760);

    m_nav = new QListWidget;
    m_nav->setObjectName("sidebar");
    m_nav->setFixedWidth(210);
    m_nav->addItems({"Dashboard", "Emulator Manager", "Android Diagnostics", "Device Settings",
                     "Game Launcher", "Performance", "Logs", "About"});

    m_pages = new QStackedWidget;
    for (auto* page : {BuildDashboard(), BuildEmulator(), BuildDiagnostics(), BuildSettings(),
                       BuildLauncher(), BuildPerformance(), BuildLogs(), BuildAbout()}) {
        m_pages->addWidget(page);
    }
    connect(m_nav, &QListWidget::currentRowChanged, this, [this](int row) {
        m_pages->setCurrentIndex(row);
        // Плавное появление страницы; эффект снимается, чтобы не тормозить отрисовку таблиц.
        auto* page = m_pages->currentWidget();
        auto* effect = new QGraphicsOpacityEffect(page);
        page->setGraphicsEffect(effect);
        auto* fade = new QPropertyAnimation(effect, "opacity", effect);
        fade->setDuration(180);
        fade->setStartValue(0.0);
        fade->setEndValue(1.0);
        connect(fade, &QPropertyAnimation::finished, page, [page] { page->setGraphicsEffect(nullptr); });
        fade->start();
    });

    auto* central = new QWidget;
    auto* row = new QHBoxLayout(central);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addWidget(m_nav);
    row->addWidget(m_pages, 1);
    setCentralWidget(central);
    m_nav->setCurrentRow(0);

    auto* logTimer = new QTimer(this);
    connect(logTimer, &QTimer::timeout, this, [this] { DrainLog(); });
    logTimer->start(500);
    auto* perfTimer = new QTimer(this);
    connect(perfTimer, &QTimer::timeout, this, [this] { SamplePerformance(); });
    perfTimer->start(m_config.refreshIntervalMs);

    Refresh();
}

QPushButton* MainWindow::Button(const QString& text, std::function<void()> onClick, bool accent) {
    auto* button = new QPushButton(text);
    if (accent) {
        button->setObjectName("accent");
    }
    connect(button, &QPushButton::clicked, this, [onClick] { onClick(); });
    return button;
}

QWidget* MainWindow::BuildDashboard() {
    QVBoxLayout* layout = nullptr;
    auto* page = Page("Dashboard", layout);
    auto* grid = new QGridLayout;
    m_emulatorCard = Card(grid, 0, 0, "Emulator Status");
    m_androidCard = Card(grid, 0, 1, "Android Status");
    m_adbCard = Card(grid, 0, 2, "ADB Status");
    m_cpuCard = Card(grid, 1, 0, "CPU Usage (компьютер)");
    m_ramCard = Card(grid, 1, 1, "RAM Usage (компьютер)");
    for (int i = 0; i < 3; ++i) {
        grid->setColumnStretch(i, 1);
    }
    layout->addLayout(grid);

    layout->addWidget(new QLabel("Quick Actions"));
    auto* actions = new QHBoxLayout;
    m_instanceBox = new QComboBox;
    m_instanceBox->setMinimumWidth(180);
    connect(m_instanceBox, &QComboBox::textActivated, this, [this](const QString& name) {
        m_config.instance = name.toStdString();
        SaveConfig();
        Refresh();
    });
    actions->addWidget(m_instanceBox);
    actions->addWidget(Button("Обновить", [this] { Refresh(); }, true));
    auto* start = Button("Запустить", [this] {
        const auto context = MakeContext();
        RunAction("Запуск инстанса", [context] { return gui::StartInstance(context); }, true);
    });
    auto* stop = Button("Остановить", [this] { StopInstanceAction(false); });
    m_actionButtons << start << stop;
    actions->addWidget(start);
    actions->addWidget(stop);
    actions->addStretch();
    layout->addLayout(actions);
    m_problems = Note();
    layout->addWidget(m_problems);
    layout->addStretch();
    return page;
}

QWidget* MainWindow::BuildEmulator() {
    QVBoxLayout* layout = nullptr;
    auto* page = Page("Emulator Manager", layout);
    m_instances = Table({"Инстанс", "Состояние", "CPU", "RAM, МБ", "ADB"});
    m_instances->setMinimumHeight(220);
    connect(m_instances, &QTableWidget::cellClicked, this, [this](int row, int) {
        m_config.instance = m_instances->item(row, 0)->text().toStdString();
        SaveConfig();
        Refresh();
    });
    layout->addWidget(m_instances);
    auto* actions = new QHBoxLayout;
    auto* start = Button("Запустить", [this] {
        const auto context = MakeContext();
        RunAction("Запуск инстанса", [context] { return gui::StartInstance(context); }, true);
    }, true);
    auto* stop = Button("Остановить (ACPI)", [this] { StopInstanceAction(false); });
    auto* force = Button("Выключить принудительно", [this] { StopInstanceAction(true); });
    for (auto* button : {start, stop, force}) {
        m_actionButtons << button;
        actions->addWidget(button);
    }
    actions->addStretch();
    layout->addLayout(actions);

    layout->addWidget(new QLabel("Путь к adb.exe"));
    layout->addWidget(Note(
        "Пусто = автопоиск (сначала HD-Adb.exe из BlueStacks). Встроенный ADB старый и может не "
        "выполнять shell-команды: тогда укажите adb.exe из Android SDK Platform-Tools."));
    auto* pathRow = new QHBoxLayout;
    m_adbPath = new QLineEdit(Q(m_config.adbPath));
    pathRow->addWidget(m_adbPath, 1);
    pathRow->addWidget(Button("Выбрать…", [this] {
        const auto file = QFileDialog::getOpenFileName(this, "adb.exe", {}, "adb (adb.exe HD-Adb.exe)");
        if (!file.isEmpty()) {
            m_adbPath->setText(file);
        }
    }));
    pathRow->addWidget(Button("Сохранить", [this] {
        m_config.adbPath = m_adbPath->text().trimmed().toStdString();
        SaveConfig();
        Refresh();
    }));
    layout->addLayout(pathRow);
    layout->addStretch();
    return page;
}

QWidget* MainWindow::BuildDiagnostics() {
    QVBoxLayout* layout = nullptr;
    auto* page = Page("Android Diagnostics", layout);
    m_diag = Table({"Категория", "Параметр", "Значение", "Источник"});
    m_diag->setMinimumHeight(420);
    layout->addWidget(m_diag, 1);
    m_warnings = Note();
    layout->addWidget(m_warnings);
    auto* actions = new QHBoxLayout;
    actions->addWidget(Button("Обновить", [this] { Refresh(); }, true));
    actions->addStretch();
    layout->addLayout(actions);
    return page;
}

QWidget* MainWindow::BuildSettings() {
    QVBoxLayout* layout = nullptr;
    auto* page = Page("Device Settings", layout);

    layout->addWidget(new QLabel("Экран Android (штатные команды wm и settings через ADB)"));
    auto* form = new QGridLayout;
    m_width = OptionalSpin(7680);
    m_height = OptionalSpin(7680);
    m_dpi = OptionalSpin(640);
    m_rotation = new QComboBox;
    m_rotation->addItems({"не менять", "0°", "90°", "180°", "270°"});
    const std::pair<const char*, QWidget*> fields[] = {
        {"Ширина", m_width}, {"Высота", m_height}, {"DPI", m_dpi}, {"Поворот", m_rotation}};
    int column = 0;
    for (const auto& [name, widget] : fields) {
        form->addWidget(new QLabel(QString::fromUtf8(name)), 0, column);
        form->addWidget(widget, 1, column++);
    }
    layout->addLayout(form);
    auto* displayActions = new QHBoxLayout;
    auto* apply = Button("Применить", [this] {
        settings::DisplayRequest request;
        if ((m_width->value() == 0) != (m_height->value() == 0)) {
            QMessageBox::warning(this, "Экран", "Ширина и высота задаются вместе.");
            return;
        }
        if (m_width->value() > 0) {
            request.size = adb::ScreenSize{m_width->value(), m_height->value()};
        }
        if (m_dpi->value() > 0) {
            request.dpi = m_dpi->value();
        }
        if (m_rotation->currentIndex() > 0) {
            request.rotation = m_rotation->currentIndex() - 1;
        }
        const auto context = MakeContext();
        RunAction("Настройки экрана", [context, request] { return gui::ApplyDisplay(context, request); }, true);
    }, true);
    auto* restore = Button("Восстановить из копии…", [this] {
        const auto file = QFileDialog::getOpenFileName(
            this, "Резервная копия",
            QString::fromStdU16String((m_appDir / "config" / "backups").u16string()),
            "Android display (android-display.*.json)");
        if (file.isEmpty()) {
            return;
        }
        const std::filesystem::path path(file.toStdU16String());
        const auto context = MakeContext();
        RunAction("Восстановление", [context, path] { return gui::RestoreDisplay(context, path); }, true);
    });
    auto* reset = Button("Сбросить разрешение и DPI", [this] {
        const auto context = MakeContext();
        RunAction("Сброс", [context] { return gui::ResetDisplay(context); }, true);
    });
    for (auto* button : {apply, restore, reset}) {
        m_actionButtons << button;
        displayActions->addWidget(button);
    }
    displayActions->addStretch();
    layout->addLayout(displayActions);

    layout->addWidget(new QLabel("Параметры инстанса (bluestacks.conf, только чтение)"));
    m_current = Table({"Параметр", "Текущее значение"});
    m_current->setMinimumHeight(250);
    layout->addWidget(m_current);

    auto* planRow = new QHBoxLayout;
    m_cpus = OptionalSpin(256);
    m_ram = OptionalSpin(262144);
    m_fps = OptionalSpin(240);
    for (const auto& [name, widget] : {std::pair{"CPU", m_cpus}, std::pair{"RAM, МБ", m_ram},
                                       std::pair{"FPS", m_fps}}) {
        planRow->addWidget(new QLabel(QString::fromUtf8(name)));
        planRow->addWidget(widget);
    }
    planRow->addWidget(Button("Проверить значения", [this] {
        settings::EmulatorSettings requested;
        if (m_cpus->value() > 0) {
            requested.cpus = m_cpus->value();
        }
        if (m_ram->value() > 0) {
            requested.ramMb = m_ram->value();
        }
        if (m_fps->value() > 0) {
            requested.maxFps = m_fps->value();
        }
        const auto plan = settings::PlanChanges(m_snapshot.current, requested, settings::DetectHostLimits());
        QStringList lines;
        for (const auto& c : plan.changes) {
            lines << Q(c.label + ": " + c.currentValue.value_or("?") + " → " + c.newValue);
        }
        for (const auto& i : plan.issues) {
            lines << (i.blocking ? "Ошибка: " : "Предупреждение: ") + Q(i.message);
        }
        if (plan.Ok() && plan.RequiresRestart()) {
            lines << "Внесите значения в настройках BlueStacks и перезапустите инстанс.";
        }
        m_plan->setText(lines.isEmpty() ? QStringLiteral("Изменений нет.") : lines.join('\n'));
    }));
    planRow->addStretch();
    layout->addLayout(planRow);
    m_plan = Note(
        "CPU, RAM, FPS и режим производительности меняются только в самом BlueStacks: "
        "официального интерфейса для записи у него нет, поэтому программа его файлы не правит.");
    layout->addWidget(m_plan);
    auto* backupRow = new QHBoxLayout;
    auto* backup = Button("Резервная копия конфигурации BlueStacks", [this] {
        const auto context = MakeContext();
        RunAction("Резервная копия", [context] { return gui::BackupConfigs(context); }, false);
    });
    m_actionButtons << backup;
    backupRow->addWidget(backup);
    backupRow->addStretch();
    layout->addLayout(backupRow);
    layout->addStretch();
    return page;
}

QWidget* MainWindow::BuildLauncher() {
    QVBoxLayout* layout = nullptr;
    auto* page = Page("Game Launcher", layout);
    auto* top = new QHBoxLayout;
    m_search = new QLineEdit;
    m_search->setPlaceholderText("Поиск по названию или package name");
    connect(m_search, &QLineEdit::textChanged, this, [this] { FillApps(); });
    top->addWidget(m_search, 1);
    top->addWidget(Button("Найти Free Fire", [this] {
        m_search->setText("freefire");
        if (!m_snapshot.apps || launcher::FindFreeFire(*m_snapshot.apps).empty()) {
            m_appsStatus->setText("Free Fire не найдена в списке приложений инстанса.");
        }
    }));
    layout->addLayout(top);
    m_appsTable = Table({"Название", "Package name", "Версия"});
    m_appsTable->setMinimumHeight(360);
    layout->addWidget(m_appsTable, 1);
    auto* actions = new QHBoxLayout;
    auto add = [&](const QString& text, ActionResult (*call)(const Context&, const std::string&), bool accent) {
        auto* button = Button(text, [this, text, call] {
            const auto package = SelectedPackage().toStdString();
            if (package.empty()) {
                m_appsStatus->setText("Сначала выберите приложение.");
                return;
            }
            const auto context = MakeContext();
            RunAction(text, [context, package, call] { return call(context, package); }, false);
        }, accent);
        m_actionButtons << button;
        actions->addWidget(button);
    };
    add("Запустить", &gui::LaunchApp, true);
    add("Проверить процесс", &gui::AppState, false);
    add("Закрыть приложение", &gui::StopApp, false);
    actions->addStretch();
    layout->addLayout(actions);
    m_appsStatus = Note();
    layout->addWidget(m_appsStatus);
    return page;
}

QWidget* MainWindow::BuildPerformance() {
    QVBoxLayout* layout = nullptr;
    auto* page = Page("Performance", layout);
    auto* grid = new QGridLayout;
    const char* titles[6] = {"CPU эмулятора", "RAM эмулятора", "GPU эмулятора", "FPS", "Температура",
                             "Статус эмулятора"};
    for (int i = 0; i < 6; ++i) {
        m_perf[i] = Card(grid, i / 3, i % 3, QString::fromUtf8(titles[i]));
        grid->setColumnStretch(i % 3, 1);
    }
    layout->addLayout(grid);
    layout->addWidget(new QLabel("CPU компьютера, %"));
    m_cpuGraph = new Sparkline;
    layout->addWidget(m_cpuGraph);
    layout->addWidget(new QLabel("RAM компьютера, %"));
    m_ramGraph = new Sparkline;
    layout->addWidget(m_ramGraph);
    layout->addStretch();
    return page;
}

QWidget* MainWindow::BuildLogs() {
    QVBoxLayout* layout = nullptr;
    auto* page = Page("Logs", layout);
    m_logView = new QPlainTextEdit;
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(2000);
    m_logView->setMinimumHeight(480);
    layout->addWidget(m_logView, 1);
    return page;
}

QWidget* MainWindow::BuildAbout() {
    QVBoxLayout* layout = nullptr;
    auto* page = Page("About", layout);
    layout->addWidget(Note("Android Device Lab 1.0.0\nУправление и диагностика BlueStacks 5."));
    layout->addWidget(Note(
        "Программа не изменяет APK, не вмешивается в процессы игр, не меняет идентификаторы "
        "устройства и не обходит античит. Игры могут распознавать эмулятор и вести себя иначе, "
        "чем на телефоне."));
    layout->addStretch();
    return page;
}

Context MainWindow::MakeContext() const {
    Context context;
    context.appDir = m_appDir;
    context.adbPath = m_config.adbPath;
    context.instance = m_snapshot.instance.empty() ? m_config.instance : m_snapshot.instance;
    if (!m_config.instance.empty()) {
        context.instance = m_config.instance;
        bool exists = false;
        for (const auto& i : m_snapshot.instances) {
            exists = exists || i.name == m_config.instance;
        }
        if (!exists) {
            context.instance = m_snapshot.instance;
        }
    }
    return context;
}

void MainWindow::SaveConfig() {
    const auto error = core::SaveAppConfig(m_config, m_appDir / "config" / "settings.json");
    if (!error.empty()) {
        logging::GetLogger()->error("{}", error);
        statusBar()->showMessage(Q(error), 8000);
    }
}

void MainWindow::Refresh() {
    if (m_refreshing) {
        return;
    }
    m_refreshing = true;
    statusBar()->showMessage("Обновление…");
    Context context{m_appDir, m_config.adbPath, m_config.instance};
    Watch<Snapshot>(this, QtConcurrent::run([context] { return Collect(context); }),
                    [this, context](const Snapshot& snapshot) {
                        m_refreshing = false;
                        statusBar()->clearMessage();
                        // Пока шёл сбор, пользователь мог выбрать другой инстанс или ADB.
                        if (context.instance != m_config.instance || context.adbPath != m_config.adbPath) {
                            Refresh();
                            return;
                        }
                        Apply(snapshot);
                    });
}

void MainWindow::Apply(const Snapshot& s) {
    m_snapshot = s;

    m_emulatorCard->setText(!s.bluestacksFound ? QStringLiteral("BlueStacks не найден")
                            : s.instance.empty()
                                ? QStringLiteral("Нет инстансов")
                                : Q(s.instance) + (s.running ? "\nзапущен" : "\nостановлен"));
    const auto* version = s.report.Find("Android Version");
    m_androidCard->setText(version && version->value ? "Android " + Q(*version->value)
                                                     : QStringLiteral("недоступно"));
    m_adbCard->setText(!s.serial.empty() ? "подключён\n" + Q(s.serial)
                       : s.adbPath.empty() ? QStringLiteral("ADB не найден")
                                           : QStringLiteral("не подключён"));
    m_adbCard->setToolTip(Q(s.adbPath));

    QStringList problems;
    for (const auto& p : s.problems) {
        problems << Q(p);
    }
    if (!s.adbError.empty()) {
        problems << "ADB: " + Q(s.adbError);
    }
    m_problems->setText(problems.join('\n'));

    m_instanceBox->clear();
    m_instances->setRowCount(0);
    for (const auto& i : s.instances) {
        m_instanceBox->addItem(Q(i.name));
        AddRow(m_instances, {Q(i.name), Q(i.error.empty() ? i.vmState : i.error),
                             i.cpus ? QString::number(*i.cpus) : "—",
                             i.memoryMb ? QString::number(*i.memoryMb) : "—",
                             i.adbEndpoint.empty() ? "—" : Q(i.adbEndpoint)});
    }
    m_instanceBox->setCurrentText(Q(s.instance));

    m_diag->setRowCount(0);
    for (const auto& item : s.report.items) {
        AddRow(m_diag, {Q(item.category), Q(item.name), item.value ? Q(*item.value) : "недоступно",
                        Q(item.source)});
        m_diag->item(m_diag->rowCount() - 1, 2)->setToolTip(Q(item.note));
    }
    QStringList warnings;
    for (const auto& w : s.report.warnings) {
        warnings << Q(w);
    }
    m_warnings->setText(warnings.join('\n'));

    m_current->setRowCount(0);
    auto setting = [&](const char* name, const std::optional<int>& v) {
        AddRow(m_current, {QString::fromUtf8(name), v ? QString::number(*v) : "недоступно"});
    };
    setting("Ширина", s.current.width);
    setting("Высота", s.current.height);
    setting("DPI", s.current.dpi);
    setting("CPU-ядра", s.current.cpus);
    setting("RAM, МБ", s.current.ramMb);
    setting("Max FPS", s.current.maxFps);

    FillApps();
}

void MainWindow::FillApps() {
    m_appsTable->setRowCount(0);
    if (!m_snapshot.apps) {
        m_appsStatus->setText("Список приложений недоступен. " + Q(m_snapshot.appsError));
        return;
    }
    const auto query = m_search->text().toStdString();
    for (const auto& app : launcher::SearchApps(*m_snapshot.apps, query)) {
        AddRow(m_appsTable, {Q(app.label), Q(app.package), Q(app.versionName)});
    }
    m_appsStatus->setText(QString("Показано: %1").arg(m_appsTable->rowCount()));
}

QString MainWindow::SelectedPackage() const {
    const int row = m_appsTable->currentRow();
    return row < 0 || !m_appsTable->item(row, 1) ? QString() : m_appsTable->item(row, 1)->text();
}

void MainWindow::StopInstanceAction(bool force) {
    if (force && QMessageBox::question(this, "Принудительное выключение",
                                       "Несохранённые данные в Android могут потеряться. Продолжить?") !=
                     QMessageBox::Yes) {
        return;
    }
    const auto context = MakeContext();
    RunAction("Остановка инстанса", [context, force] { return gui::StopInstance(context, force); }, true);
}

void MainWindow::RunAction(const QString& title, std::function<ActionResult()> action, bool refreshAfter) {
    if (m_acting) {
        return;
    }
    m_acting = true;
    for (auto* button : m_actionButtons) {
        button->setEnabled(false);
    }
    statusBar()->showMessage(title + "…");
    logging::GetLogger()->info("Action: {}", title.toStdString());
    Watch<ActionResult>(this, QtConcurrent::run(std::move(action)),
                        [this, title, refreshAfter](const ActionResult& result) {
                            m_acting = false;
                            for (auto* button : m_actionButtons) {
                                button->setEnabled(true);
                            }
                            statusBar()->clearMessage();
                            if (!result.ok) {
                                QMessageBox::warning(this, title, Q(result.message));
                            } else {
                                statusBar()->showMessage(Q(result.message), 10000);
                            }
                            if (m_appsStatus && !refreshAfter) {
                                m_appsStatus->setText(Q(result.message));
                            }
                            if (refreshAfter) {
                                Refresh();
                            }
                        });
}

void MainWindow::SamplePerformance() {
    if (m_sampling) {
        return;
    }
    m_sampling = true;
    auto monitor = m_monitor;
    using performance::PerformanceSnapshot;
    Watch<PerformanceSnapshot>(this, QtConcurrent::run([monitor] { return monitor->Sample(); }),
                               [this](const PerformanceSnapshot& s) {
        m_sampling = false;
        m_cpuCard->setText(Percent(s.hostCpuPercent));
        if (s.hostRamUsedMb.value && s.hostRamTotalMb.value && *s.hostRamTotalMb.value > 0) {
            m_ramCard->setText(QString("%1 / %2 МБ").arg(*s.hostRamUsedMb.value, 0, 'f', 0)
                                   .arg(*s.hostRamTotalMb.value, 0, 'f', 0));
            m_ramGraph->Add(100.0 * *s.hostRamUsedMb.value / *s.hostRamTotalMb.value);
        } else {
            m_ramCard->setText("недоступно");
        }
        if (s.hostCpuPercent.value) {
            m_cpuGraph->Add(*s.hostCpuPercent.value);
        }
        m_perf[0]->setText(Percent(s.emulatorCpuPercent));
        m_perf[1]->setText(s.emulatorRamMb.value
                               ? QString::number(*s.emulatorRamMb.value, 'f', 0) + " МБ" : "недоступно");
        m_perf[2]->setText(Percent(s.emulatorGpuPercent));
        m_perf[3]->setText(s.emulatorFps.value ? QString::number(*s.emulatorFps.value) : "недоступно");
        m_perf[4]->setText(s.hardwareTemperature.value
                               ? QString::number(*s.hardwareTemperature.value) + " °C" : "недоступно");
        m_perf[5]->setText(Q(s.emulatorStatus));
        m_perf[3]->setToolTip(Q(s.emulatorFps.note));
        m_perf[4]->setToolTip(Q(s.hardwareTemperature.note));
    });
}

void MainWindow::DrainLog() {
    std::deque<std::string> lines;
    {
        std::lock_guard lock(m_log->mutex);
        lines.swap(m_log->lines);
    }
    for (const auto& line : lines) {
        m_logView->appendPlainText(Q(line).trimmed());
    }
}

}  // namespace adl::gui
