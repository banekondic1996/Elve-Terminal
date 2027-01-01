#include "HistoryPanel.h"
#include "BashFiles.h"
#include "Theme.h"

#include <QContextMenuEvent>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// Lets long words wrap: zero-width spaces are break opportunities.
QString breakable(const QString &text)
{
    QString result;
    int run = 0;
    for (const QChar c : text) {
        result += c;
        run = c.isSpace() ? 0 : run + 1;
        if (run >= 16 || c == '/' || c == '=') {
            result += QChar(0x200b);
            run = 0;
        }
    }
    return result;
}

class HistoryRow : public QFrame {
public:
    HistoryRow(HistoryPanel *panel, const QString &path, const QString &command)
        : m_panel(panel), m_command(command)
    {
        setObjectName("historyRow");
        setCursor(Qt::PointingHandCursor);
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(12, 8, 6, 8);
        auto *label = new QLabel;
        label->setTextFormat(Qt::PlainText);
        label->setText(breakable(command));
        label->setWordWrap(true);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        layout->addWidget(label, 1);

        auto *remove = new CloseRowButton;
        QObject::connect(remove, &QToolButton::clicked, panel, [panel, path, command] {
            emit panel->removeRequested(path, command);
        });
        layout->addWidget(remove, 0, Qt::AlignTop);
    }

protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->pos()))
            emit m_panel->run(m_command);
    }
    void contextMenuEvent(QContextMenuEvent *event) override
    {
        emit m_panel->menuRequested(m_command, event->globalPos());
    }

private:
    class CloseRowButton : public QToolButton {
    public:
        CloseRowButton()
        {
            setObjectName("closeTab");
            setIcon(theme::icon("clear", theme::iconColor()));
            setIconSize({theme::px(11), theme::px(11)});
            setFixedSize(theme::px(20), theme::px(20));
            setToolTip("Remove from history");
            setFocusPolicy(Qt::NoFocus);
        }

    protected:
        bool event(QEvent *e) override
        {
            if (e->type() == QEvent::Enter)
                setIcon(theme::icon("clear", Qt::white));
            else if (e->type() == QEvent::Leave)
                setIcon(theme::icon("clear", theme::iconColor()));
            return QToolButton::event(e);
        }
    };

    HistoryPanel *m_panel;
    QString m_command;
};

} // namespace

HistoryPanel::HistoryPanel()
{
    setObjectName("sidePanel");
    setAttribute(Qt::WA_StyledBackground);
    setMinimumWidth(theme::px(220));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *header = new QWidget;
    header->setObjectName("header");
    header->setAttribute(Qt::WA_StyledBackground);
    auto *text = new QVBoxLayout(header);
    text->setContentsMargins(20, 16, 16, 16);
    auto *title = new QLabel("Command History");
    title->setObjectName("title");
    text->addWidget(title);
    m_source = new QLabel;
    m_source->setObjectName("subtitle");
    m_source->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    text->addWidget(m_source);
    layout->addWidget(header);

    m_scroll = new QScrollArea;
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(m_scroll, 1);
}

void HistoryPanel::scrollToTop()
{
    m_scroll->verticalScrollBar()->setValue(0);
}

void HistoryPanel::invalidate()
{
    setMinimumWidth(theme::px(220));
    m_size = -2;
}

void HistoryPanel::show(const QString &path)
{
    const QFileInfo info(path);
    if (m_rows && path == m_path && info.lastModified() == m_modified && info.size() == m_size)
        return;
    m_path = path;
    m_modified = info.lastModified();
    m_size = info.size();

    QString shown = path;
    if (shown.startsWith(QDir::homePath() + '/'))
        shown.replace(0, QDir::homePath().size(), "~");
    m_source->setText("Click to execute  ·  " + shown);
    m_source->setToolTip(path);

    // New commands go on top, so show them. Removing an older entry keeps the place.
    const QStringList commands = bashfiles::recentCommands(path);
    const QString newest = commands.isEmpty() ? QString() : commands.first();
    const bool keepPlace = path == m_shownPath && newest == m_newest;
    m_shownPath = path;
    m_newest = newest;
    const int position = keepPlace ? m_scroll->verticalScrollBar()->value() : 0;
    auto *body = new QWidget;
    m_rows = new QVBoxLayout(body);
    m_rows->setContentsMargins(10, 10, 10, 10);
    m_rows->setSpacing(8);
    for (const QString &command : commands)
        m_rows->addWidget(new HistoryRow(this, path, command));
    if (commands.isEmpty()) {
        auto *empty = new QLabel("No commands yet");
        empty->setAlignment(Qt::AlignCenter);
        empty->setContentsMargins(0, 30, 0, 0);
        m_rows->addWidget(empty);
    }
    m_rows->addStretch(1);
    m_scroll->setWidget(body);
    body->adjustSize();
    m_scroll->verticalScrollBar()->setValue(position);
}
