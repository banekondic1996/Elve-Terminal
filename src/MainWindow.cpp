#include "MainWindow.h"
#include "BlurEffect.h"
#include "HistoryDock.h"
#include "HistoryPanel.h"
#include "TabStrip.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDataStream>
#include <QDesktopServices>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QProcess>
#include <QSaveFile>
#include <QShortcut>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QtMath>

static QString historyFile() { return QDir::home().filePath(".bash_history"); }
static QString bashrcFile() { return QDir::home().filePath(".bashrc"); }

static QToolButton *toolButton(const QString &icon, const QString &tip)
{
    auto *button = new QToolButton;
    button->setProperty("iconName", icon); // recoloured when the theme changes
    button->setIcon(theme::icon(icon, theme::iconColor()));
    button->setIconSize({16, 16});
    button->setToolTip(tip);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus); // keep the terminal focused
    return button;
}

static QWidget *named(QWidget *widget, const char *name)
{
    widget->setObjectName(QLatin1String(name));
    widget->setAttribute(Qt::WA_StyledBackground);
    return widget;
}

MainWindow::MainWindow(TerminalTab *adopt, const QString &startDirectory)
    : m_settings(Settings::load())
{
    theme::setUiScale(m_settings.uiScale);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground); // for background opacity
    setWindowTitle(QStringLiteral("Elve Terminal"));
    resize(1000, 600);

    auto *central = new QWidget;
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(buildTopBar());

    m_terminals = new QStackedWidget;
    m_historyPanel = new HistoryPanel;
    const int historyWidth = qMax(220, QSettings().value("historyWidth", 340).toInt());
    m_dock = new HistoryDock(m_terminals, m_historyPanel, historyWidth);
    m_terminals->installEventFilter(this); // the blur follows the terminal area
    connect(m_dock, &HistoryDock::opened, this, [this] {
        m_historyPanel->scrollToTop();
        refreshHistory();
    });
    connect(m_historyPanel, &HistoryPanel::run, this, [this](const QString &command) {
        send(command + '\r');
        focusTerminal();
    });
    connect(m_historyPanel, &HistoryPanel::menuRequested, this, &MainWindow::showHistoryMenu);
    // Queued: the row that asked is destroyed when the list is rebuilt.
    connect(m_historyPanel, &HistoryPanel::removeRequested, this, &MainWindow::removeFromHistory,
            Qt::QueuedConnection);

    m_pages = new QStackedWidget;
    m_pages->addWidget(m_dock);
    m_pages->addWidget(buildSettingsPage());
    m_pages->addWidget(buildAliasPage());
    layout->addWidget(m_pages, 1);
    layout->addWidget(buildInputBar());
    setCentralWidget(central);

    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        TerminalTab *tab = currentTab();
        if (!tab || !now)
            return;
        for (Pane *pane : tab->panes()) {
            if (pane == now || pane->isAncestorOf(now))
                tab->setCurrent(pane);
        }
    });

    auto *slow = new QTimer(this);
    connect(slow, &QTimer::timeout, this, [this] {
        refreshTabNames();
        refreshHistory();
    });
    slow->start(1000);

    auto *colors = new QTimer(this);
    connect(colors, &QTimer::timeout, this, &MainWindow::followSystemColors);
    colors->start(2000);

    auto *idle = new QTimer(this);
    connect(idle, &QTimer::timeout, this, [this] {
        bool sound = false;
        for (int i = 0; i < m_terminals->count(); ++i) {
            for (Pane *pane : tabAt(i)->panes())
                sound = pane->wentIdle(3000) || sound;
        }
        if (sound && m_settings.beepOnIdle)
            beep();
    });
    idle->start(200);

    m_blur = new BlurEffect(this);

    auto *search = new QShortcut(QKeySequence("Ctrl+Shift+F"), this);
    connect(search, &QShortcut::activated, this, [this] {
        if (m_pages->currentIndex() == Terminals && currentPane())
            currentPane()->toggleSearch();
    });

    applySettings();
    if (adopt)
        attachTab(adopt);
    else if (!startDirectory.isEmpty())
        attachTab(new TerminalTab(startDirectory, m_settings));
    else
        addTab();
}

QWidget *MainWindow::buildTopBar()
{
    auto *bar = named(new QWidget, "topBar");
    m_topBar = bar;
    auto *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(4, 0, 4, 0);
    layout->setSpacing(2);

    auto *add = toolButton("add", "New tab");
    connect(add, &QToolButton::clicked, this, &MainWindow::addTab);
    m_strip = new TabStrip(add, toolButton("left", "Previous tab"), toolButton("right", "Next tab"));
    m_tabs = m_strip->bar();
    connect(m_tabs, &QTabBar::currentChanged, this, [this](int index) {
        if (index < 0)
            return;
        auto *tab = static_cast<TerminalTab *>(m_tabs->tabData(index).value<QWidget *>());
        m_terminals->setCurrentWidget(tab);
        refreshHistory();
        focusTerminal();
    });
    m_tabs->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tabs, &QWidget::customContextMenuRequested, this, &MainWindow::showTabMenu);
    layout->addWidget(m_strip, 1);

    m_passwordButton = toolButton("lock", "Quick Password (right-click to change)");
    m_passwordButton->setObjectName("password");
    connect(m_passwordButton, &QToolButton::clicked, this, &MainWindow::usePassword);
    m_passwordButton->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_passwordButton, &QWidget::customContextMenuRequested, this, &MainWindow::askPassword);
    layout->addWidget(m_passwordButton);

    auto *clearConsole = toolButton("trash", "Clear Console && Kill Process");
    connect(clearConsole, &QToolButton::clicked, this, [this] {
        QPointer<Pane> pane = currentPane();
        if (!pane)
            return;
        pane->sendText(QStringLiteral("\x03"));
        QTimer::singleShot(100, this, [pane] {
            if (!pane)
                return;
            pane->clear();
            pane->sendText(QStringLiteral("\x0c")); // redraw the prompt
            pane->focusTerminal();
        });
    });
    layout->addWidget(clearConsole);

    auto *clearInput = toolButton("clear", "Clear Current Line (Ctrl+U)");
    connect(clearInput, &QToolButton::clicked, this, [this] { send("\x15"); focusTerminal(); });
    layout->addWidget(clearInput);

    auto *kill = toolButton("kill", "Kill Process (Ctrl+C)");
    connect(kill, &QToolButton::clicked, this, [this] { send("\x03"); focusTerminal(); });
    layout->addWidget(kill);

    m_historyButton = new QPushButton(theme::icon("history", theme::iconColor()), " History");
    m_historyButton->setObjectName("historyButton");
    m_historyButton->setCheckable(true);
    m_historyButton->setCursor(Qt::PointingHandCursor);
    m_historyButton->setFocusPolicy(Qt::NoFocus);
    connect(m_historyButton, &QPushButton::clicked, this, [this](bool on) {
        showPage(Terminals);
        m_historyButton->setChecked(on);
        m_dock->setOpen(on);
    });
    layout->addWidget(m_historyButton);

    auto *menuButton = toolButton("menu", "Menu");
    connect(menuButton, &QToolButton::clicked, this, [this, menuButton] {
        QMenu menu(this);
        menu.addAction(theme::icon("window", theme::iconColor()), "New Window", this,
                       [] { (new MainWindow)->show(); });
        menu.addAction(theme::icon("save", theme::iconColor()), "Save output as", this,
                       [this] { saveOutput(); });
        menu.addAction(theme::icon("file", theme::iconColor()), "Create .history file", this,
                       [this] { createFolderHistory(); });
        menu.addAction(theme::icon("edit", theme::iconColor()), "Control Aliases", this,
                       [this] { loadAliases(); showPage(AliasPage); });
        menu.addAction(theme::icon("settings", theme::iconColor()), "Settings", this,
                       [this] { showPage(SettingsPage); });
        menu.exec(menuButton->mapToGlobal(QPoint(menuButton->width() - menu.sizeHint().width(),
                                           menuButton->height() + 5)));
    });
    layout->addWidget(menuButton);
    return bar;
}

QWidget *MainWindow::pageHeader(const QString &title, const QString &subtitle, bool closable)
{
    auto *header = named(new QWidget, "header");
    auto *layout = new QHBoxLayout(header);
    layout->setContentsMargins(20, 16, 16, 16);
    auto *text = new QVBoxLayout;
    auto *heading = new QLabel(title);
    heading->setObjectName("title");
    text->addWidget(heading);
    if (!subtitle.isEmpty()) {
        auto *sub = new QLabel(subtitle);
        sub->setObjectName("subtitle");
        text->addWidget(sub);
    }
    layout->addLayout(text, 1);
    if (closable) {
        auto *close = toolButton("clear", "Close");
        connect(close, &QToolButton::clicked, this, [this] { showPage(Terminals); });
        layout->addWidget(close, 0, Qt::AlignTop);
    }
    return header;
}

QWidget *MainWindow::buildSettingsPage()
{
    auto *page = named(new QWidget, "page");
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(pageHeader("Terminal Settings", {}, true));

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto *body = new QWidget;
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(8);

    const auto changed = [this] { settingsChanged(); };

    layout->addWidget(new QLabel("Font Family"));
    auto *font = new QComboBox;
    for (const char *name : {"Consolas", "JetBrains Mono", "Fira Code", "Courier New", "Monaco"})
        font->addItem(name, QString::fromLatin1(name));
    font->addItem("System Monospace", QStringLiteral("monospace"));
    font->setCurrentIndex(qMax(0, font->findData(m_settings.fontFamily)));
    layout->addWidget(font);
    auto *fontNote = new QLabel;
    fontNote->setObjectName("subtitle");
    fontNote->setWordWrap(true);
    const auto describeFont = [this, fontNote] {
        const QString used = theme::fontFamily(m_settings.fontFamily);
        fontNote->setText(m_settings.fontFamily + " is not installed, using " + used + ".");
        fontNote->setVisible(used != m_settings.fontFamily && m_settings.fontFamily != "monospace");
    };
    describeFont();
    layout->addWidget(fontNote);
    connect(font, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this, font, changed, describeFont] {
        m_settings.fontFamily = font->currentData().toString();
        describeFont();
        changed();
    });

    // Applying a theme is slow, so dragging a slider applies it every half second.
    m_applyTimer = new QTimer(this);
    m_applyTimer->setSingleShot(true);
    m_applyTimer->setInterval(500);
    connect(m_applyTimer, &QTimer::timeout, this, changed);

    // `onRelease`: for the UI scale, which would move the slider under the mouse.
    const auto slider = [&](const QString &label, const QString &unit, int min, int max,
                            int Settings::*field, bool onRelease = false) {
        auto *caption = new QLabel;
        const auto describe = [=](int v) { caption->setText(label + ": " + QString::number(v) + unit); };
        describe(m_settings.*field);
        auto *control = new QSlider(Qt::Horizontal);
        control->setRange(min, max);
        control->setValue(m_settings.*field);
        connect(control, &QSlider::valueChanged, this,
                [this, field, describe, control, onRelease](int v) {
            m_settings.*field = v;
            describe(v);
            if (!(onRelease && control->isSliderDown()) && !m_applyTimer->isActive())
                m_applyTimer->start();
        });
        connect(control, &QSlider::sliderReleased, this, [this, changed] {
            m_applyTimer->stop();
            changed();
        });
        layout->addSpacing(8);
        layout->addWidget(caption);
        layout->addWidget(control);
    };
    slider("Font Size", "px", 10, 24, &Settings::fontSize);
    slider("UI Scale", "%", 75, 200, &Settings::uiScale, true);

    layout->addSpacing(8);
    layout->addWidget(new QLabel("Theme"));
    auto *themes = new QComboBox;
    const auto ids = theme::ids();
    for (const QString &id : ids)
        themes->addItem(theme::displayName(id), id);
    themes->setCurrentIndex(themes->findData(m_settings.theme));
    connect(themes, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, themes, changed] {
        m_settings.theme = themes->currentData().toString();
        changed();
    });
    layout->addWidget(themes);

    slider("Color Hue", QStringLiteral("°"), 0, 360, &Settings::hue);
    slider("Brightness", "%", 50, 150, &Settings::brightness);
    slider("Background Opacity", "%", 50, 100, &Settings::opacity);

    const auto check = [&](const QString &label, bool Settings::*field) {
        auto *box = new QCheckBox(label);
        box->setChecked(m_settings.*field);
        connect(box, &QCheckBox::toggled, this, [this, field, changed](bool on) {
            m_settings.*field = on;
            changed();
        });
        layout->addSpacing(8);
        layout->addWidget(box);
    };
    check("Blur behind terminal (needs opacity below 100%)", &Settings::blur);
    m_blurNote = new QLabel;
    m_blurNote->setObjectName("subtitle");
    m_blurNote->setWordWrap(true);
    layout->addWidget(m_blurNote);
    check("Auto-hide history", &Settings::autoHideHistory);
    check("Beep when output stops (3s idle)", &Settings::beepOnIdle);
    check("Show input box at bottom", &Settings::showInputBox);
    layout->addStretch(1);

    const auto controls = body->findChildren<QWidget *>();
    for (QWidget *control : controls) {
        if (qobject_cast<QComboBox *>(control) || qobject_cast<QSlider *>(control)) {
            control->setFocusPolicy(Qt::StrongFocus);
            control->installEventFilter(this);
        }
    }

    scroll->setWidget(body);
    outer->addWidget(scroll, 1);
    return page;
}

QWidget *MainWindow::buildAliasPage()
{
    auto *page = named(new QWidget, "page");
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(pageHeader("Bash Aliases", "Saved to ~/.bashrc", true));

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto *body = new QWidget;
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(12, 12, 12, 12);
    m_aliasRows = new QVBoxLayout;
    layout->addLayout(m_aliasRows);

    auto *add = new QPushButton("+ Add Alias");
    connect(add, &QPushButton::clicked, this, [this] { addAliasRow({}); });
    layout->addWidget(add);
    auto *save = new QPushButton("Save Aliases");
    save->setObjectName("primary");
    connect(save, &QPushButton::clicked, this, &MainWindow::saveAliases);
    layout->addWidget(save);
    layout->addStretch(1);

    scroll->setWidget(body);
    outer->addWidget(scroll, 1);
    return page;
}

QWidget *MainWindow::buildInputBar()
{
    m_inputBar = named(new QWidget, "inputBar");
    auto *layout = new QHBoxLayout(m_inputBar);
    layout->setContentsMargins(8, 4, 8, 4);
    m_input = new QLineEdit;
    m_input->setPlaceholderText("Type here to send to terminal...");
    m_input->installEventFilter(this);
    // The shell line mirrors the box as you type.
    connect(m_input, &QLineEdit::textEdited, this, [this](const QString &text) {
        if (!m_lastInput.isEmpty())
            send("\x15");
        send(text);
        m_lastInput = text;
    });
    layout->addWidget(m_input);
    return m_inputBar;
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    // The wheel scrolls the settings page; it must not change the control under the mouse.
    if (event->type() == QEvent::Wheel
        && (qobject_cast<QComboBox *>(watched) || qobject_cast<QSlider *>(watched))) {
        event->ignore();
        return true;
    }
    if (m_blur && watched == m_terminals
        && (event->type() == QEvent::Resize || event->type() == QEvent::Move
            || event->type() == QEvent::Show || event->type() == QEvent::Hide))
        updateBlur();
    if (watched == m_input && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            send("\r");
            m_input->clear();
            m_lastInput.clear();
            return true;
        }
        if (key == Qt::Key_Tab) {
            send("\t");
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::addTab()
{
    TerminalTab *last = tabAt(m_terminals->count() - 1);
    attachTab(new TerminalTab(last ? last->directory() : QDir::homePath(), m_settings));
}

void MainWindow::attachTab(TerminalTab *tab)
{
    connect(tab, &TerminalTab::menuRequested, this, &MainWindow::showTerminalMenu);
    connect(tab, &TerminalTab::emptied, this, &MainWindow::closeTab);
    m_terminals->addWidget(tab);

    const QSignalBlocker block(m_tabs);
    const int index = m_tabs->addTab(QString());
    m_tabs->setTabData(index, QVariant::fromValue<QWidget *>(tab));
    m_tabs->setCurrentIndex(index);
    m_terminals->setCurrentWidget(tab);
    showPage(Terminals);
    refreshTabNames();
    refreshHistory();
}

// Moves a tab, with its shells still running, into a window of its own.
void MainWindow::detachTab(int index)
{
    if (index < 0 || m_tabs->count() < 2)
        return;
    auto *tab = static_cast<TerminalTab *>(m_tabs->tabData(index).value<QWidget *>());
    disconnect(tab, nullptr, this, nullptr);
    m_terminals->removeWidget(tab);
    m_tabs->removeTab(index);
    refreshTabNames();

    auto *window = new MainWindow(tab);
    window->resize(size());
    window->show();
    window->activateWindow();
    window->focusTerminal();
}

void MainWindow::showTabMenu(const QPoint &pos)
{
    const int index = m_tabs->tabAt(pos);
    if (index < 0)
        return;
    QPointer<QWidget> tab = m_tabs->tabData(index).value<QWidget *>();
    QMenu menu(this);
    QAction *detach = menu.addAction(theme::icon("window", theme::iconColor()), "Detach Tab", this,
                                     [this, tab] {
        // Look the tab up again: it may have closed while the menu was open.
        for (int i = 0; tab && i < m_tabs->count(); ++i) {
            if (m_tabs->tabData(i).value<QWidget *>() == tab) {
                detachTab(i);
                return;
            }
        }
    });
    detach->setEnabled(m_tabs->count() > 1);
    menu.exec(m_tabs->mapToGlobal(pos));
}

void MainWindow::saveOutput()
{
    QPointer<Pane> pane = currentPane();
    if (!pane)
        return;
    const QString suggestion = QDir(pane->currentDirectory()).filePath(
        "terminal-output-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".txt");
    const QString textFilter = "Text file (*.txt)", htmlFilter = "HTML page (*.html)";
    QString filter = textFilter;
    QString path = QFileDialog::getSaveFileName(this, "Save output as", suggestion,
                                                textFilter + ";;" + htmlFilter, &filter);
    if (path.isEmpty() || !pane)
        return;

    // The name's ending decides; without one, the chosen file type does.
    const QString suffix = QFileInfo(path).suffix().toLower();
    bool html = suffix == "html" || suffix == "htm";
    if (filter == htmlFilter && suffix == "txt" && path == suggestion) {
        path.chop(3);
        path += "html";
        html = true;
    } else if (suffix.isEmpty()) {
        html = filter == htmlFilter;
        path += html ? ".html" : ".txt";
    }

    QSaveFile file(path);
    const QByteArray data = pane->output(html, m_settings);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        QMessageBox::warning(this, "Could not save the output", file.errorString());
    focusTerminal();
}

void MainWindow::closeTab(TerminalTab *tab)
{
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (m_tabs->tabData(i).value<QWidget *>() != tab)
            continue;
        if (m_tabs->count() == 1) { // the last shell exited
            close();
            return;
        }
        m_terminals->removeWidget(tab);
        tab->deleteLater();
        m_tabs->removeTab(i);
        refreshTabNames();
        focusTerminal();
        return;
    }
}

TerminalTab *MainWindow::tabAt(int index) const
{
    return static_cast<TerminalTab *>(m_terminals->widget(index));
}

TerminalTab *MainWindow::currentTab() const
{
    return static_cast<TerminalTab *>(m_terminals->currentWidget());
}

Pane *MainWindow::currentPane() const
{
    TerminalTab *tab = currentTab();
    return tab ? tab->current() : nullptr;
}

void MainWindow::send(const QString &text)
{
    if (Pane *pane = currentPane())
        pane->sendText(text);
}

void MainWindow::focusTerminal()
{
    if (Pane *pane = currentPane())
        pane->focusTerminal();
}

void MainWindow::refreshTabNames()
{
    const bool closable = m_tabs->count() > 1;
    for (int i = 0; i < m_tabs->count(); ++i) {
        auto *tab = static_cast<TerminalTab *>(m_tabs->tabData(i).value<QWidget *>());
        const QString dir = tab->directory();
        const QString base = dir == "/" ? dir : QFileInfo(dir).fileName();
        const QString name = QStringLiteral("▶ %1:bash").arg(base);
        if (m_tabs->tabText(i) != name)
            m_tabs->setTabText(i, name);

        QWidget *button = m_tabs->tabButton(i, QTabBar::RightSide);
        if (closable && !button) {
            auto *close = new CloseButton;
            connect(close, &QToolButton::clicked, this, [this, tab] { closeTab(tab); });
            m_tabs->setTabButton(i, QTabBar::RightSide, close);
        } else if (!closable && button) {
            m_tabs->setTabButton(i, QTabBar::RightSide, nullptr);
            button->deleteLater();
        }
    }
    m_strip->relayout();
}

void MainWindow::runCommand(QString command)
{
    command = command.trimmed();
    if (command.isEmpty())
        return;
    for (const char *manager : {"pacman ", "apt ", "dnf ", "zypper "}) {
        if (command.startsWith(QLatin1String(manager))) {
            command.prepend("sudo ");
            break;
        }
    }
    send(command + '\r');
    focusTerminal();
}

void MainWindow::showTerminalMenu(Pane *pane, const QPoint &pos)
{
    TerminalTab *tab = currentTab();
    tab->setCurrent(pane);
    const QString selection = pane->selectedText().trimmed();
    QPointer<Pane> target = pane;

    QMenu menu(this);
    QAction *copy = menu.addAction("Copy", this, [selection] {
        QApplication::clipboard()->setText(selection);
    });
    copy->setEnabled(!selection.isEmpty());
    menu.addAction("Paste", this, [target] {
        if (target)
            target->pasteClipboard();
    });
    menu.addSeparator();
    menu.addAction("Open Current Folder", this, [target] {
        if (target)
            QDesktopServices::openUrl(QUrl::fromLocalFile(target->currentDirectory()));
    });
    menu.addSeparator();
    const auto split = [this](Qt::Orientation orientation) {
        if (currentTab() && !currentTab()->split(orientation, m_settings))
            QMessageBox::information(this, "Elve Terminal", "Maximum 2 splits per tab");
    };
    // "Horizontal" means a horizontal divider: panes stacked.
    menu.addAction("Split Horizontal", this, [split] { split(Qt::Vertical); });
    menu.addAction("Split Vertical", this, [split] { split(Qt::Horizontal); });

    if (!selection.isEmpty()) {
        menu.addSeparator();
        QStringList words = selection.simplified().split(' ');
        for (QString &word : words)
            word = bashfiles::shellQuote(word);
        const QString packages = words.join(' ');
        const bashfiles::PackageManager manager = bashfiles::packageManager(
            "/etc/os-release",
            [](const QString &program) { return !QStandardPaths::findExecutable(program).isEmpty(); });
        if (!manager.command.isEmpty()) {
            menu.addAction("Install with " + manager.name, this, [this, manager, packages] {
                runCommand(manager.command + ' ' + packages);
            });
        }
        menu.addSeparator();
        menu.addAction("Web Search", this, [selection] {
            QUrl url("https://www.google.com/search");
            url.setQuery("q=" + QString::fromLatin1(QUrl::toPercentEncoding(selection)));
            QDesktopServices::openUrl(url);
        });
    }
    menu.exec(pos);
}

void MainWindow::showHistoryMenu(const QString &command, const QPoint &pos)
{
    const QString copy = command; // the list may be rebuilt while the menu is open
    QMenu menu(this);
    menu.addAction("Execute Command", this, [this, copy] { send(copy + '\r'); focusTerminal(); });
    menu.addAction("Copy to Input", this, [this, copy] { send(copy); focusTerminal(); });
    menu.addSeparator();
    menu.addAction("Copy", this, [copy] { QApplication::clipboard()->setText(copy); });
    menu.exec(pos);
}

void MainWindow::refreshHistory()
{
    Pane *pane = currentPane();
    if (!pane || m_historyPanel->isHidden())
        return;
    m_historyPanel->show(bashfiles::historyFileFor(pane->currentDirectory(),
                                                   Pane::historyListPath(), historyFile()));
}

void MainWindow::removeFromHistory(const QString &path, const QString &command)
{
    QString error;
    if (!bashfiles::removeCommand(path, command, &error))
        QMessageBox::warning(this, "Could not remove the command", error);
    refreshHistory();
    focusTerminal();
}

void MainWindow::createFolderHistory()
{
    Pane *pane = currentPane();
    if (!pane)
        return;
    const QString dir = pane->currentDirectory();
    QString error;
    if (!bashfiles::enableFolderHistory(dir, Pane::historyListPath(), &error)) {
        QMessageBox::warning(this, "Could not create .history", error);
        return;
    }
    pane->reloadHistory();
    refreshHistory();
    QMessageBox::information(this, "Elve Terminal",
                             "This folder now has its own history:\n" + QDir(dir).filePath(".history"));
    focusTerminal();
}

void MainWindow::usePassword()
{
    if (m_password.isEmpty()) {
        askPassword();
        return;
    }
    send(m_password + '\r');
    focusTerminal();
}

void MainWindow::askPassword()
{
    bool ok = false;
    const QString password = QInputDialog::getText(
        this, "Quick Password", "Enter a password to save for quick sudo access",
        QLineEdit::Password, {}, &ok);
    if (ok && !password.isEmpty()) {
        m_password = password;
        m_passwordButton->setProperty("saved", true);
        m_passwordButton->style()->unpolish(m_passwordButton);
        m_passwordButton->style()->polish(m_passwordButton);
    }
    focusTerminal();
}

void MainWindow::showPage(Page page)
{
    m_pages->setCurrentIndex(page);
    if (page == SettingsPage) {
        const QString reason = m_blur->unavailableReason();
        m_blurNote->setText(reason);
        m_blurNote->setVisible(!reason.isEmpty());
    }
    if (page != Terminals) {
        m_dock->setOpen(false);
        m_historyButton->setChecked(false);
    } else {
        focusTerminal();
    }
    updateBlur();
}

void MainWindow::loadAliases()
{
    while (QLayoutItem *item = m_aliasRows->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    m_loadedAliases = bashfiles::readAliases(bashrcFile());
    for (const auto &alias : std::as_const(m_loadedAliases))
        addAliasRow(alias);
    if (m_loadedAliases.isEmpty())
        addAliasRow({});
}

void MainWindow::addAliasRow(const bashfiles::Alias &alias)
{
    auto *row = new QWidget;
    row->setProperty("line", alias.line);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *name = new QLineEdit(alias.name);
    name->setObjectName("name");
    name->setPlaceholderText("Alias name");
    auto *command = new QLineEdit(alias.command);
    command->setObjectName("command");
    command->setPlaceholderText("Command");
    auto *remove = new QPushButton(QStringLiteral("✕"));
    remove->setObjectName("danger");
    connect(remove, &QPushButton::clicked, row, [row] {
        row->hide();
        row->setProperty("removed", true);
    });
    layout->addWidget(name, 2);
    layout->addWidget(command, 3);
    layout->addWidget(remove);
    m_aliasRows->addWidget(row);
}

void MainWindow::saveAliases()
{
    QVector<bashfiles::Alias> edited;
    for (int i = 0; i < m_aliasRows->count(); ++i) {
        QWidget *row = m_aliasRows->itemAt(i)->widget();
        if (row->property("removed").toBool())
            continue;
        const QString name = row->findChild<QLineEdit *>("name")->text().trimmed();
        const QString command = row->findChild<QLineEdit *>("command")->text().trimmed();
        const int line = row->property("line").toInt();
        if (name.isEmpty() && command.isEmpty() && line < 0)
            continue;
        if (!bashfiles::isValidAliasName(name) || command.isEmpty()) {
            QMessageBox::warning(this, "Aliases not saved",
                                 "Every alias needs a command and a name without spaces, "
                                 "quotes or '='. Problem: \"" + name + "\"");
            return;
        }
        edited.push_back({name, command, line});
    }

    QString error;
    if (!bashfiles::writeAliases(bashrcFile(), m_loadedAliases, edited, &error)) {
        QMessageBox::warning(this, "Error saving aliases", error);
        return;
    }
    loadAliases(); // line numbers have changed
    QMessageBox::information(this, "Elve Terminal",
                             "Aliases saved. Run  source ~/.bashrc  in other open terminals.\n"
                             "The previous file is in ~/.bashrc.elve-bak");
    showPage(Terminals);
    send("source ~/.bashrc\r");
}

void MainWindow::applySettings()
{
    theme::setUiScale(m_settings.uiScale);
    setStyleSheet(theme::styleSheet(m_settings));
    static_cast<RippleTabBar *>(m_tabs)->setRippleColor(
        theme::accentColor(m_settings));
    for (int i = 0; i < m_terminals->count(); ++i) {
        for (Pane *pane : tabAt(i)->panes())
            pane->apply(m_settings);
    }
    m_inputBar->setVisible(m_settings.showInputBox);
    m_dock->setAutoHide(m_settings.autoHideHistory);
    m_blur->setTitleBarPalette(theme::titleBarScheme(m_settings));
    applyScale();
    updateBlur();
}

void MainWindow::followSystemColors()
{
    if (m_settings.theme != "system" || !theme::refreshSystemColors())
        return;
    const auto windows = QApplication::topLevelWidgets();
    for (QWidget *widget : windows) {
        if (auto *window = qobject_cast<MainWindow *>(widget))
            window->applySettings();
    }
}

// Sizes set in code; the stylesheet scales its own.
void MainWindow::applyScale()
{
    using theme::px;
    m_topBar->setFixedHeight(px(42));
    const auto buttons = findChildren<QToolButton *>();
    for (QToolButton *button : buttons) {
        if (button->objectName().startsWith("close"))
            continue;
        button->setIconSize({px(16), px(16)});
        const QString name = button->property("iconName").toString();
        if (!name.isEmpty())
            button->setIcon(theme::icon(name, theme::iconColor()));
    }
    m_historyButton->setIcon(theme::icon("history", theme::iconColor()));
    m_historyButton->setIconSize({px(16), px(16)});
    m_historyButton->setFixedHeight(px(30));
    m_strip->applyScale();
    m_strip->relayout();
    m_historyPanel->invalidate();
    refreshHistory();
}

// Settings are shared, so every window follows.
void MainWindow::settingsChanged()
{
    m_settings.save();
    const auto windows = QApplication::topLevelWidgets();
    for (QWidget *widget : windows) {
        if (auto *window = qobject_cast<MainWindow *>(widget)) {
            window->m_settings = m_settings;
            window->applySettings();
        }
    }
}

void MainWindow::updateBlur()
{
    // Deferred so that layout changes have settled.
    QTimer::singleShot(0, this, [this] {
        QRect area;
        if (m_settings.blur && m_settings.opacity < 100 && m_terminals->isVisible())
            area = QRect(m_terminals->mapTo(this, QPoint()), m_terminals->size());
        m_blur->setArea(area);
        m_blur->setTitleBarPalette(theme::titleBarScheme(m_settings));
    });
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    QSettings().setValue("historyWidth", m_dock->panelWidth());
    QMainWindow::closeEvent(event);
}

// An 800 Hz tone that fades out, played through whichever player is installed.
void MainWindow::beep()
{
    static const QString path = [] {
        const QString file = QDir::temp().filePath(
            QStringLiteral("elve-beep-%1.wav").arg(QApplication::applicationPid()));
        const int rate = 22050, samples = rate / 2;
        QFile out(file);
        if (!out.open(QIODevice::WriteOnly))
            return QString();
        QDataStream s(&out);
        s.setByteOrder(QDataStream::LittleEndian);
        s.writeRawData("RIFF", 4);
        s << quint32(36 + samples * 2);
        s.writeRawData("WAVEfmt ", 8);
        s << quint32(16) << quint16(1) << quint16(1) << quint32(rate) << quint32(rate * 2)
          << quint16(2) << quint16(16);
        s.writeRawData("data", 4);
        s << quint32(samples * 2);
        for (int i = 0; i < samples; ++i) {
            const double t = double(i) / rate;
            s << qint16(0.3 * 32767 * qPow(1.0 / 30, t / 0.5) * qSin(2 * M_PI * 800 * t));
        }
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, [file] { QFile::remove(file); });
        return file;
    }();
    for (const char *player : {"pw-play", "paplay", "aplay"}) {
        const QString exe = QStandardPaths::findExecutable(player);
        if (!exe.isEmpty() && !path.isEmpty() && QProcess::startDetached(exe, {path}))
            return;
    }
    QApplication::beep();
}
