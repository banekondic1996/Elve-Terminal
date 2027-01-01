#pragma once
#include "BashFiles.h"
#include "TerminalTab.h"

#include <QMainWindow>

class QLabel;
class QLineEdit;
class QPushButton;
class BlurEffect;
class HistoryDock;
class HistoryPanel;
class QTimer;
class QStackedWidget;
class TabStrip;
class QTabBar;
class QToolButton;
class QVBoxLayout;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    // With a tab: takes over that tab (detaching) instead of opening a new one.
    explicit MainWindow(TerminalTab *adopt = nullptr, const QString &startDirectory = {});

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    enum Page { Terminals, SettingsPage, AliasPage };

    QWidget *buildTopBar();
    QWidget *buildSettingsPage();
    QWidget *buildAliasPage();
    QWidget *buildInputBar();
    QWidget *pageHeader(const QString &title, const QString &subtitle, bool closable);

    void addTab();
    void attachTab(TerminalTab *tab);
    void detachTab(int index);
    void showTabMenu(const QPoint &pos);
    void saveOutput();
    void closeTab(TerminalTab *tab);
    TerminalTab *tabAt(int index) const;
    TerminalTab *currentTab() const;
    Pane *currentPane() const;
    void send(const QString &text);
    void focusTerminal();
    void refreshTabNames();

    void runCommand(QString command);
    void showTerminalMenu(Pane *pane, const QPoint &pos);
    void showHistoryMenu(const QString &command, const QPoint &pos);
    void refreshHistory();
    void removeFromHistory(const QString &path, const QString &command);
    void createFolderHistory();
    void usePassword();
    void askPassword();

    void showPage(Page page);
    void loadAliases();
    void addAliasRow(const bashfiles::Alias &alias);
    void saveAliases();

    void applySettings();
    void followSystemColors();
    void settingsChanged();
    void applyScale();
    void updateBlur();
    void beep();

    Settings m_settings;
    QString m_password; // kept in memory only
    QVector<bashfiles::Alias> m_loadedAliases;

    TabStrip *m_strip = nullptr;
    QTabBar *m_tabs = nullptr;
    HistoryDock *m_dock = nullptr;
    BlurEffect *m_blur = nullptr;
    QWidget *m_topBar = nullptr;
    QLabel *m_blurNote = nullptr;
    QTimer *m_applyTimer = nullptr;
    QStackedWidget *m_terminals = nullptr;
    QStackedWidget *m_pages = nullptr;
    HistoryPanel *m_historyPanel = nullptr;
    QPushButton *m_historyButton = nullptr;
    QToolButton *m_passwordButton = nullptr;
    QVBoxLayout *m_aliasRows = nullptr;
    QWidget *m_inputBar = nullptr;
    QLineEdit *m_input = nullptr;
    QString m_lastInput;
};
