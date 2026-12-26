// The tab row: animated tabs, the "+" button, and stacked arrows on overflow.
#pragma once
#include <QColor>
#include <QTabBar>
#include <QToolButton>
#include <QVariantAnimation>

// A tab bar that ripples from the point where a tab is clicked.
class RippleTabBar : public QTabBar {
    Q_OBJECT
public:
    explicit RippleTabBar(QWidget *parent = nullptr);
    void setRippleColor(const QColor &color) { m_color = color; }

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    QVariantAnimation m_animation;
    QColor m_color{"#58a6ff"};
    QPoint m_origin;
    int m_index = -1;
};

// Tab close button: red background and white cross on hover.
class CloseButton : public QToolButton {
    Q_OBJECT
public:
    CloseButton();
    void applyScale();

protected:
    bool event(QEvent *event) override;
};

class TabStrip : public QWidget {
    Q_OBJECT
public:
    TabStrip(QToolButton *addButton, QToolButton *previous, QToolButton *next,
             QWidget *parent = nullptr);
    RippleTabBar *bar() const { return m_bar; }
    void relayout();
    void applyScale();
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent *) override { relayout(); }
    bool event(QEvent *event) override;

private:
    RippleTabBar *m_bar;
    QWidget *m_viewport;
    QToolButton *m_add;
    QToolButton *m_previous;
    QToolButton *m_next;
    int m_offset = 0;
};
