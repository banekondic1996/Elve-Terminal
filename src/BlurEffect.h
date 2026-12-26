// Background blur on Wayland through ext-background-effect-v1.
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

private:
    struct Private;
    QWidget *m_window;
    Private *d;
};
