// One tab: a single terminal, or two split panes.
#pragma once
#include "Theme.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QSplitter>
#include <QVector>
#include <qtermwidget.h>

class CloseButton;

class Pane : public QTermWidget {
    Q_OBJECT
public:
    Pane(const QString &directory, const Settings &settings, QWidget *parent = nullptr);
    ~Pane() override;

    static QString historyListPath();

    void apply(const Settings &settings);
    void reloadHistory();
    void toggleSearch();
    // Everything in the scrollback and on screen. `html` keeps the colours.
    QByteArray output(bool html, const Settings &settings);
    // Shows a close button in the corner (used while the tab is split).
    void setClosable(bool closable);
    QString currentDirectory();
    void focusTerminal();
    // True once, after output has been quiet for `ms` milliseconds.
    bool wentIdle(int ms);

signals:
    void menuRequested(Pane *pane, const QPoint &globalPos);
    void closeRequested();

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void placeCloseButton();

    CloseButton *m_close = nullptr;
    QElapsedTimer m_sinceOutput;
    bool m_hasNewOutput = false;
};

class TerminalTab : public QSplitter {
    Q_OBJECT
public:
    TerminalTab(const QString &directory, const Settings &settings, QWidget *parent = nullptr);

    Pane *current() const;
    void setCurrent(Pane *pane) { m_current = pane; }
    const QVector<Pane *> &panes() const { return m_panes; }
    bool split(Qt::Orientation orientation, const Settings &settings);
    QString directory();

signals:
    void menuRequested(Pane *pane, const QPoint &globalPos);
    void emptied(TerminalTab *tab);

private:
    Pane *addPane(const QString &directory, const Settings &settings);
    void removePane(Pane *pane);
    void updateCloseButtons();

    QVector<Pane *> m_panes;
    QPointer<Pane> m_current;
    QString m_directory;
};
