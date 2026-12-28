// Wayland extras for a window: background blur (ext-background-effect-v1) and
// the title bar colours on KDE (org_kde_kwin_server_decoration_palette).
#pragma once
#include <QObject>
#include <QRect>
#include <QString>

class QWidget;

class BlurEffect : public QObject {
public:
    // True if the running Wayland compositor offers the protocol. Usable before QApplication.
    static bool compositorHasProtocol();

    explicit BlurEffect(QWidget *window);
    ~BlurEffect() override;

    // Empty string when blur works, otherwise why it does not.
    QString unavailableReason();
    // Blur behind `area` (window coordinates). An empty rectangle removes the blur.
    void setArea(const QRect &area);
    // Colours the KWin title bar from a .colors file; empty restores the default.
    void setTitleBarPalette(const QString &path);

private:
    struct Private;
    QWidget *m_window;
    Private *d;
};
