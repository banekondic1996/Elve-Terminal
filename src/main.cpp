#include "BlurEffect.h"
#include "MainWindow.h"

#include <QApplication>
#include <QDir>
#include <QFontDatabase>
#include <QIcon>
#include <QProcess>

#include <algorithm>

// Inside the AppImage: use the bundled data, and keep AppImage settings out of the shells.
static void prepareAppImage()
{
    const QString appDir = qEnvironmentVariable("APPDIR");
    if (appDir.isEmpty() || !QCoreApplication::applicationDirPath().startsWith(appDir))
        return;
    qputenv("ELVE_QTERMWIDGET_DATA", (appDir + "/usr/share/qtermwidget5").toUtf8());

    const QDir fonts(appDir + "/usr/share/elve-terminal/fonts");
    const auto files = fonts.entryList(QDir::Files);
    for (const QString &file : files)
        QFontDatabase::addApplicationFont(fonts.filePath(file));

    const auto keys = QProcess::systemEnvironment();
    for (const QString &entry : keys) {
        const QByteArray key = entry.section('=', 0, 0).toUtf8();
        if (key != "ELVE_QTERMWIDGET_DATA" && key != "PATH" && key != "XDG_DATA_DIRS"
            && entry.section('=', 1).contains(appDir))
            qunsetenv(key.constData());
    }
    // Set by the AppImage launcher script on GNOME and XFCE.
    if (qEnvironmentVariable("QT_QPA_PLATFORMTHEME") == "gtk2")
        qunsetenv("QT_QPA_PLATFORMTHEME");
    for (const char *key : {"APPDIR", "APPIMAGE", "ARGV0", "OWD"})
        qunsetenv(key);
    for (const char *key : {"PATH", "XDG_DATA_DIRS"}) {
        QStringList parts = qEnvironmentVariable(key).split(':', Qt::SkipEmptyParts);
        parts.erase(std::remove_if(parts.begin(), parts.end(),
                                   [&](const QString &p) { return p.startsWith(appDir); }),
                    parts.end());
        qputenv(key, parts.join(':').toUtf8());
    }
}

int main(int argc, char *argv[])
{
    // Qt 5 often runs through XWayland. Blur needs a native Wayland window, so ask
    // for one when the compositor can blur. An explicit QT_QPA_PLATFORM wins.
    const bool preferWayland = qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")
                               && BlurEffect::compositorHasProtocol();
    if (preferWayland)
        qputenv("QT_QPA_PLATFORM", "wayland;xcb");
    QApplication app(argc, argv);
    if (preferWayland)
        qunsetenv("QT_QPA_PLATFORM"); // not for the programs run in the terminal
    QApplication::setOrganizationName("elve");
    QApplication::setApplicationName("elve-terminal");
    QApplication::setDesktopFileName("elve-terminal");

    prepareAppImage();

    QIcon icon;
    for (int size : {16, 32, 48, 64, 128, 256})
        icon.addFile(QStringLiteral(":/icons/%1x%1.png").arg(size));
    app.setWindowIcon(icon);

    (new MainWindow)->show();
    return app.exec();
}
