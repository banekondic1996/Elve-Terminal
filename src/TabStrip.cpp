#include "TabStrip.h"
#include "Theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

RippleTabBar::RippleTabBar(QWidget *parent)
    : QTabBar(parent)
{
    m_animation.setStartValue(0.0);
    m_animation.setEndValue(1.0);
    m_animation.setDuration(450);
    m_animation.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_animation, &QVariantAnimation::valueChanged, this, [this] { update(); });
    connect(&m_animation, &QVariantAnimation::finished, this, [this] {
        m_index = -1;
        update();
    });
}

void RippleTabBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_origin = event->pos();
        m_index = tabAt(m_origin);
        if (m_index >= 0) {
            m_animation.stop();
            m_animation.start();
        }
    }
    QTabBar::mousePressEvent(event);
}

void RippleTabBar::paintEvent(QPaintEvent *event)
{
    QTabBar::paintEvent(event);
    if (m_index < 0 || m_index >= count())
        return;
    const qreal t = m_animation.currentValue().toReal();
    const QRect tab = tabRect(m_index).adjusted(0, theme::px(3), -theme::px(2), 0);
    QPainterPath clip;
    clip.addRoundedRect(tab, 4, 4);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setClipPath(clip);
    QColor color = m_color;
    color.setAlphaF(0.75 * (1.0 - t));
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    const qreal radius = 8 + t * tab.width();
    painter.drawEllipse(QPointF(m_origin), radius, radius);
}

CloseButton::CloseButton()
{
    setObjectName("closeTab");
    setIcon(theme::icon("clear", theme::iconColor()));
    applyScale();
    setToolTip("Close tab");
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
}

void CloseButton::applyScale()
{
    setIcon(theme::icon("clear", theme::iconColor()));
    setIconSize({theme::px(11), theme::px(11)});
    setFixedSize(theme::px(18), theme::px(18));
}

bool CloseButton::event(QEvent *event)
{
    if (event->type() == QEvent::Enter)
        setIcon(theme::icon("clear", Qt::white));
    else if (event->type() == QEvent::Leave)
        setIcon(theme::icon("clear", theme::iconColor()));
    return QToolButton::event(event);
}

TabStrip::TabStrip(QToolButton *addButton, QToolButton *previous, QToolButton *next,
                   QWidget *parent)
    : QWidget(parent), m_add(addButton), m_previous(previous), m_next(next)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_viewport = new QWidget(this); // clips the tab bar when it is too wide
    m_bar = new RippleTabBar(m_viewport);
    m_bar->setExpanding(false);
    m_bar->setDrawBase(false);
    m_bar->setMovable(true);
    m_bar->setElideMode(Qt::ElideRight);
    m_bar->setUsesScrollButtons(false);
    m_bar->setFocusPolicy(Qt::NoFocus);
    for (QToolButton *button : {m_add, m_previous, m_next})
        button->setParent(this);
    m_previous->setObjectName("arrow");
    m_next->setObjectName("arrow");
    applyScale();

    connect(m_previous, &QToolButton::clicked, this,
            [this] { m_bar->setCurrentIndex(m_bar->currentIndex() - 1); });
    connect(m_next, &QToolButton::clicked, this,
            [this] { m_bar->setCurrentIndex(m_bar->currentIndex() + 1); });
    connect(m_bar, &QTabBar::currentChanged, this, [this] { relayout(); });
    connect(m_bar, &QTabBar::tabMoved, this, [this] { relayout(); });
}

QSize TabStrip::sizeHint() const { return {theme::px(200), theme::px(40)}; }
QSize TabStrip::minimumSizeHint() const { return {theme::px(160), theme::px(40)}; }

void TabStrip::applyScale()
{
    using theme::px;
    m_add->setFixedSize(px(28), px(28));
    m_add->setIconSize({px(16), px(16)});
    for (QToolButton *arrow : {m_previous, m_next}) {
        arrow->setFixedSize(px(20), px(17));
        arrow->setIconSize({px(12), px(12)});
    }
    const auto closers = m_bar->findChildren<CloseButton *>();
    for (CloseButton *button : closers)
        button->applyScale();
    updateGeometry();
}

bool TabStrip::event(QEvent *event)
{
    if (event->type() == QEvent::LayoutRequest || event->type() == QEvent::Show)
        relayout();
    return QWidget::event(event);
}

void TabStrip::relayout()
{
    const int count = m_bar->count();
    const QSize hint = m_bar->sizeHint();
    m_bar->resize(hint.width(), hint.height());
    const int content = count ? m_bar->tabRect(count - 1).right() + 1 : 0;

    const bool overflow = content + m_add->width() + 4 > width();
    const int left = overflow ? m_previous->width() + 4 : 0;
    const int view = qMax(0, qMin(content, width() - left - m_add->width() - 4));
    m_viewport->setGeometry(left, 0, view, height());

    // Keep the current tab in sight.
    const int current = m_bar->currentIndex();
    if (current >= 0) {
        const QRect tab = m_bar->tabRect(current);
        m_offset = qMin(m_offset, tab.left());
        m_offset = qMax(m_offset, tab.right() + 1 - view);
    }
    m_offset = qBound(0, m_offset, qMax(0, content - view));
    const int top = height() - hint.height();
    m_bar->move(-m_offset, top);

    // Tabs have a 3px top margin; centre the buttons on the visible part.
    const int centre = top + theme::px(3) + (hint.height() - theme::px(3)) / 2;
    m_add->move(left + view + 4, centre - m_add->height() / 2);
    m_previous->setVisible(overflow);
    m_next->setVisible(overflow);
    m_previous->move(0, centre - m_previous->height());
    m_next->move(0, centre);
    m_previous->setEnabled(current > 0);
    m_next->setEnabled(current < count - 1);
}
