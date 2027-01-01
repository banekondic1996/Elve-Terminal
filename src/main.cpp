#include "BlurEffect.h"
#include "MainWindow.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QFontDatabase>
#include <QIcon>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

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

// The app was briefly called Banana Terminal: bring back settings changed there.
static void importBananaSettings()
{
    QString path;
    {
        const QSettings banana("banana", "banana-terminal");
        const auto keys = banana.allKeys();
        if (keys.isEmpty())
            return;
        QSettings current;
        for (const QString &key : keys)
            current.setValue(key, banana.value(key));
        path = banana.fileName();
    }
    const QString list = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
                         + "/history-dirs";
    const QString bananaList =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + "/banana/banana-terminal/history-dirs";
    if (QFile::exists(bananaList)) {
        QDir().mkpath(QFileInfo(list).path());
        QFile::remove(list);
        QFile::copy(bananaList, list);
    }
    QFile::remove(path); // once only
}

// The folder to open in: one named on the command line, otherwise the one we were
// started from (how file managers usually do "Open Terminal Here").
static QString startDirectory(const QStringList &arguments)
{
    QString wanted;
    for (int i = 1; i < arguments.size(); ++i) {
        const QString &a = arguments.at(i);
        if ((a == "--working-directory" || a == "--workdir" || a == "-d") && i + 1 < arguments.size())
            wanted = arguments.at(++i);
        else if (a.startsWith("--working-directory=") || a.startsWith("--workdir="))
            wanted = a.mid(a.indexOf('=') + 1);
        else if (!a.startsWith('-'))
            wanted = a;
    }
    if (wanted.startsWith("file:"))
        wanted = QUrl(wanted).toLocalFile();
    const QFileInfo info(wanted);
    if (!wanted.isEmpty() && info.isDir())
        return info.absoluteFilePath();
    return QDir::currentPath();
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
    QApplication::setApplicationDisplayName("Elve Terminal");
    QApplication::setDesktopFileName("elve-terminal");
    importBananaSettings();

    prepareAppImage();

    QIcon icon;
    for (int size : {16, 32, 48, 64, 128, 256})
        icon.addFile(QStringLiteral(":/icons/%1x%1.png").arg(size));
    app.setWindowIcon(icon);

    (new MainWindow(nullptr, startDirectory(app.arguments())))->show();
    return app.exec();
}
