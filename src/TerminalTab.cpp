#include "TerminalTab.h"
#include "BashFiles.h"
#include "TabStrip.h"

#include <QApplication>
#include <QBuffer>
#include <QLayout>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDropEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QScrollBar>
#include <QShortcut>
#include <QToolButton>
#include <QStandardPaths>
#include <QUrl>

#include <csignal>

QString Pane::historyListPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/history-dirs";
}

Pane::Pane(const QString &directory, const Settings &settings, QWidget *parent)
    : QTermWidget(0, parent)
{
    const QString history = QDir::home().filePath(".bash_history");
    setShellProgram(QStringLiteral("bash"));
    const QString rc =
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/bashrc.sh";
    static const bool rcWritten = bashfiles::writeShellRc(rc, historyListPath());
    if (rcWritten)
        setArgs({"--rcfile", rc});
    setWorkingDirectory(QFileInfo(directory).isDir() ? directory : QDir::homePath());
    setEnvironment({"TERM=xterm-256color", "COLORTERM=truecolor",
                    "ELVE_QTERMWIDGET_DATA=", // internal to the AppImage build
                    "HISTFILE=" + history, "HISTFILESIZE=10000", "HISTSIZE=10000"});
    setHistorySize(10000);
    setScrollBarPosition(QTermWidget::ScrollBarRight);
    setKeyboardCursorShape(KeyboardCursorShape::BlockCursor);
    setBlinkingCursor(true);
    setTerminalSizeHint(false); // no "Size: 80 x 24" popup
    setMargin(8);
    apply(settings);

    // Ctrl+Shift+C / Ctrl+Shift+V (plain Ctrl+C stays an interrupt).
    const auto shortcut = [this](const char *keys, void (QTermWidget::*slot)()) {
        auto *s = new QShortcut(QKeySequence(QString::fromLatin1(keys)), this);
        s->setContext(Qt::WidgetWithChildrenShortcut);
        connect(s, &QShortcut::activated, this, slot);
    };
    shortcut("Ctrl+Shift+C", &QTermWidget::copyClipboard);
    shortcut("Ctrl+Shift+V", &QTermWidget::pasteClipboard);

    connect(this, &QTermWidget::receivedData, this, [this] {
        m_sinceOutput.restart();
        m_hasNewOutput = true;
    });
    connect(this, &QTermWidget::urlActivated, this,
            [](const QUrl &url) { QDesktopServices::openUrl(url); });

    // The inner display widget receives the mouse and drop events.
    const auto children = findChildren<QWidget *>();
    for (QWidget *child : children) {
        // The search bar keeps its own right-click menu.
        bool inSearchBar = false;
        for (QWidget *w = child; w && w != this; w = w->parentWidget())
            inSearchBar = inSearchBar || w->inherits("SearchBar");
        if (!inSearchBar)
            child->installEventFilter(this);
    }

    // Created after the event filters above, which are only for the terminal itself.
    m_close = new CloseButton;
    m_close->setObjectName("closePane");
    m_close->setToolTip("Close this pane");
    m_close->setParent(this);
    m_close->hide();
    connect(m_close, &QToolButton::clicked, this, &Pane::closeRequested);

    startShellProgram();
}

Pane::~Pane()
{
    const int pid = getShellPID();
    if (pid > 0)
        ::kill(pid, SIGHUP);
}

void Pane::apply(const Settings &s)
{
    QFont font(theme::fontFamily(s.fontFamily));
    font.setStyleHint(QFont::TypeWriter);
    font.setPixelSize(s.fontSize);
    setTerminalFont(font);
    setColorScheme(theme::colorSchemeFile(s));
    setTerminalOpacity(s.opacity / 100.0);
    if (m_close) {
        m_close->applyScale();
        placeCloseButton();
    }
}

void Pane::setClosable(bool closable)
{
    m_close->setVisible(closable);
    placeCloseButton();
}

void Pane::placeCloseButton()
{
    // Top right corner, left of the scroll bar.
    const auto *scrollBar = findChild<QScrollBar *>();
    const int inset = scrollBar ? scrollBar->sizeHint().width() : 0;
    m_close->move(width() - inset - m_close->width() - theme::px(6), theme::px(6));
    m_close->raise();
}

void Pane::resizeEvent(QResizeEvent *event)
{
    QTermWidget::resizeEvent(event);
    if (m_close)
        placeCloseButton();
}

QString Pane::currentDirectory()
{
    const QString target = QFileInfo(QStringLiteral("/proc/%1/cwd").arg(getShellPID())).symLinkTarget();
    return target.isEmpty() ? QDir::homePath() : target;
}

void Pane::reloadHistory()
{
    // Only when the shell itself is waiting; never type into a running program.
    const int foreground = getForegroundProcessId();
    if (foreground <= 0 || foreground == getShellPID())
        sendText(QString::fromLatin1(bashfiles::reloadHistorySequence));
}

void Pane::toggleSearch()
{
    toggleShowSearchBar();
    QWidget *bar = nullptr;
    const auto children = findChildren<QWidget *>();
    for (QWidget *child : children) {
        if (child->inherits("SearchBar"))
            bar = child;
    }
    if (bar) { // a plain widget only paints its style sheet background with this
        bar->setAttribute(Qt::WA_StyledBackground);
        if (QLayout *layout = bar->parentWidget()->layout())
            layout->setSpacing(0); // no see-through gap above the bar
    }
    if (bar && bar->isHidden()) {
        focusTerminal();
        return;
    }
    // QTermWidget takes these icons from the desktop theme, which may lack them.
    const std::pair<const char *, const char *> buttons[] = {{"closeButton", "clear"},
                                                             {"findPreviousButton", "up"},
                                                             {"findNextButton", "down"},
                                                             {"optionsButton", "settings"}};
    for (const auto &[name, icon] : buttons) {
        if (auto *button = findChild<QToolButton *>(QString::fromLatin1(name)))
            button->setIcon(theme::icon(QString::fromLatin1(icon), theme::iconColor()));
    }
}

QByteArray Pane::output(bool html, const Settings &s)
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
#ifdef QTERMWIDGET_HAS_HTML_EXPORT
    if (html)
        saveHistoryAsHtml(&buffer);
    else
#endif
        saveHistory(&buffer);
    buffer.close();

    QString text = QString::fromUtf8(data);
    while (text.endsWith('\n') || text.endsWith(' '))
        text.chop(1);
    text += '\n';
    if (!html)
        return text.toUtf8();
#ifndef QTERMWIDGET_HAS_HTML_EXPORT
    text = text.toHtmlEscaped(); // a stock QTermWidget has no colour export
#endif
    return theme::htmlPage(text, s).toUtf8();
}

void Pane::focusTerminal()
{
    setFocus(Qt::OtherFocusReason);
}

bool Pane::wentIdle(int ms)
{
    if (!m_hasNewOutput || m_sinceOutput.elapsed() < ms)
        return false;
    m_hasNewOutput = false;
    return true;
}

bool Pane::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ContextMenu) {
        emit menuRequested(this, static_cast<QContextMenuEvent *>(event)->globalPos());
        return true;
    }
    // Dropped files are typed as quoted paths.
    if (event->type() == QEvent::Drop) {
        auto *drop = static_cast<QDropEvent *>(event);
        QStringList paths;
        const auto urls = drop->mimeData()->urls();
        for (const QUrl &url : urls) {
            if (url.isLocalFile())
                paths << bashfiles::shellQuote(url.toLocalFile());
        }
        if (!paths.isEmpty()) {
            sendText(paths.join(' '));
            drop->acceptProposedAction();
            focusTerminal();
            return true;
        }
    }
    return QTermWidget::eventFilter(watched, event);
}

TerminalTab::TerminalTab(const QString &directory, const Settings &settings, QWidget *parent)
    : QSplitter(parent), m_directory(directory)
{
    setChildrenCollapsible(false);
    setHandleWidth(2);
    m_current = addPane(directory, settings);
}

Pane *TerminalTab::addPane(const QString &directory, const Settings &settings)
{
    auto *pane = new Pane(directory, settings);
    addWidget(pane);
    m_panes << pane;
    connect(pane, &Pane::menuRequested, this, &TerminalTab::menuRequested);
    connect(pane, &Pane::closeRequested, this, [this, pane] { removePane(pane); });
    updateCloseButtons();
    // Queued: the widget must not be destroyed from inside its own signal.
    connect(pane, &QTermWidget::finished, this, [this, pane] { removePane(pane); },
            Qt::QueuedConnection);
    return pane;
}

void TerminalTab::removePane(Pane *pane)
{
    if (!m_panes.removeOne(pane))
        return;
    pane->hide();
    pane->deleteLater();
    if (m_panes.isEmpty()) {
        emit emptied(this);
        return;
    }
    m_current = m_panes.first();
    m_current->focusTerminal();
    updateCloseButtons();
}

void TerminalTab::updateCloseButtons()
{
    for (Pane *pane : std::as_const(m_panes))
        pane->setClosable(m_panes.size() > 1);
}

Pane *TerminalTab::current() const
{
    if (m_current && m_panes.contains(m_current.data()))
        return m_current;
    return m_panes.isEmpty() ? nullptr : m_panes.first();
}

bool TerminalTab::split(Qt::Orientation orientation, const Settings &settings)
{
    if (m_panes.size() >= 2)
        return false;
    setOrientation(orientation);
    m_current = addPane(current()->currentDirectory(), settings);
    setSizes({10000, 10000});
    m_current->focusTerminal();
    return true;
}

QString TerminalTab::directory()
{
    if (Pane *pane = current()) {
        if (pane->getShellPID() > 0)
            m_directory = pane->currentDirectory();
    }
    return m_directory;
}
