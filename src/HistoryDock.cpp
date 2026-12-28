#include "HistoryDock.h"

#include <QApplication>
#include <QCursor>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QSplitter>

HistoryDock::HistoryDock(QWidget *terminals, QWidget *panel, int panelWidth)
    : m_panel(panel), m_width(panelWidth)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_split = new QSplitter(Qt::Horizontal);
    m_split->setObjectName("mainSplitter");
    m_split->setHandleWidth(4);
    m_split->setChildrenCollapsible(false);
    m_split->addWidget(terminals);
    m_split->addWidget(panel);
    m_split->setStretchFactor(0, 1);
    m_split->setStretchFactor(1, 0);
    panel->hide();
    layout->addWidget(m_split, 1);

    m_strip = new QWidget;
    m_strip->setObjectName("edgeStrip");
    m_strip->setAttribute(Qt::WA_StyledBackground);
    m_strip->setAttribute(Qt::WA_Hover);
    m_strip->setFixedWidth(5);
    m_strip->hide();
    m_strip->installEventFilter(this);
    layout->addWidget(m_strip);

    // Resizes the floating panel by its left edge.
    m_grip = new QWidget(panel);
    m_grip->setObjectName("grip");
    m_grip->setAttribute(Qt::WA_StyledBackground);
    m_grip->setCursor(Qt::SplitHCursor);
    m_grip->hide();
    m_grip->installEventFilter(this);

    // While the panel floats unpinned, watch the pointer. (Enter/leave events are
    // not dependable around popup menus.)
    m_timer.setInterval(100);
    connect(&m_timer, &QTimer::timeout, this, &HistoryDock::checkHover);
    connect(m_split, &QSplitter::splitterMoved, this, [this] { m_width = m_panel->width(); });
}

void HistoryDock::setAutoHide(bool on)
{
    if (on == m_autoHide)
        return;
    m_autoHide = on;
    m_timer.stop();
    m_strip->setVisible(on);
    m_grip->setVisible(on);
    if (on) {
        m_panel->setParent(this); // floats over the terminal, so the shell is not reflowed
        if (m_open)
            reveal();
    } else {
        m_split->addWidget(m_panel);
        m_split->setStretchFactor(1, 0);
        m_panel->setVisible(m_open);
        m_split->setSizes({qMax(200, width() - m_width), m_width});
    }
}

void HistoryDock::setOpen(bool open)
{
    m_open = open;
    m_timer.stop();
    if (open) {
        reveal();
    } else {
        m_panel->hide();
    }
}

void HistoryDock::reveal()
{
    if (m_autoHide) {
        place();
        m_panel->show();
        m_panel->raise();
        if (!m_open) {
            m_away.start();
            m_timer.start();
        }
    } else {
        m_panel->show();
        m_split->setSizes({qMax(200, width() - m_width), m_width});
    }
    emit opened();
}

void HistoryDock::checkHover()
{
    // underMouse() alone can be stale after a menu closes, so check the position too.
    const bool hovered = m_panel->underMouse()
                         && m_panel->rect().contains(m_panel->mapFromGlobal(QCursor::pos()));
    if (hovered || QApplication::activePopupWidget() || QWidget::mouseGrabber() == m_grip) {
        m_away.restart();
    } else if (m_away.elapsed() >= 1000) {
        m_timer.stop();
        m_panel->hide();
    }
}

void HistoryDock::place()
{
    const int w = qBound(m_panel->minimumWidth(), m_width, qMax(m_panel->minimumWidth(), width() - 40));
    m_panel->setGeometry(width() - w, 0, w, height());
    m_grip->setGeometry(0, 0, 6, height());
    m_grip->raise();
}

void HistoryDock::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_autoHide)
        place();
}

bool HistoryDock::eventFilter(QObject *watched, QEvent *event)
{
    if (m_autoHide) {
        if (watched == m_strip && event->type() == QEvent::Enter && m_panel->isHidden())
            reveal();
        if (watched == m_grip && event->type() == QEvent::MouseMove) {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->buttons() & Qt::LeftButton) {
                const int x = mapFromGlobal(mouse->globalPos()).x();
                m_width = qBound(m_panel->minimumWidth(), width() - x, width() - 40);
                place();
            }
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
