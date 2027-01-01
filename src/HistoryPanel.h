// The command history sidebar: click to run, X to delete.
#pragma once
#include <QDateTime>
#include <QWidget>

class QLabel;
class QScrollArea;
class QVBoxLayout;

class HistoryPanel : public QWidget {
    Q_OBJECT
public:
    HistoryPanel();
    // Re-reads `path` if it is another file or has changed on disk.
    void show(const QString &path);
    void scrollToTop(); // where the newest command is
    // Rebuild on the next show(), e.g. after the UI scale changed.
    void invalidate();

signals:
    void run(const QString &command);
    void menuRequested(const QString &command, const QPoint &globalPos);
    void removeRequested(const QString &path, const QString &command);

private:
    QLabel *m_source;
    QScrollArea *m_scroll;
    QVBoxLayout *m_rows = nullptr;
    QString m_path;
    QString m_newest;
    QString m_shownPath;
    QDateTime m_modified;
    qint64 m_size = -1;
};
