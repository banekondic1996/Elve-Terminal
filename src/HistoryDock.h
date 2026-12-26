// Places the history panel beside the terminals: docked, or auto-hidden behind
// a thin strip on the right edge that opens it on hover.
#pragma once
#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

class QSplitter;

class HistoryDock : public QWidget {
    Q_OBJECT
public:
    HistoryDock(QWidget *terminals, QWidget *panel, int panelWidth);
    void setAutoHide(bool on);
    // The History button: shows the panel and keeps it open.
    void setOpen(bool open);
    int panelWidth() const { return m_width; }

signals:
    void opened();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void reveal();
    void checkHover();
    void place();

    QSplitter *m_split;
    QWidget *m_panel;
    QWidget *m_strip;
    QWidget *m_grip;
    QTimer m_timer;
    QElapsedTimer m_away; // since the pointer was last on the panel
    int m_width;
    bool m_autoHide = false;
    bool m_open = false;
};
