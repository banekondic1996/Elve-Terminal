#include "SystemColors.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace {

QString configFile(const QString &name)
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + '/' + name;
}

// KDE stores colours as "r,g,b".
QColor kdeColor(const QSettings &file, const QString &key)
{
    const QStringList parts = file.value(key).toStringList();
    if (parts.size() < 3)
        return {};
    return QColor(parts[0].toInt(), parts[1].toInt(), parts[2].toInt());
}

bool readKde(SystemColors &out)
{
    if (!qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("KDE"))
        return false;
    const QSettings file(configFile("kdeglobals"), QSettings::IniFormat);
    out.background = kdeColor(file, "Colors:View/BackgroundNormal");
    out.foreground = kdeColor(file, "Colors:View/ForegroundNormal");
    if (!out.background.isValid() || !out.foreground.isValid())
        return false;
    out.panel = kdeColor(file, "Colors:Window/BackgroundNormal");
    out.accent = kdeColor(file, "AccentColor"); // from [General]
    if (!out.accent.isValid())
        out.accent = kdeColor(file, "Colors:Selection/BackgroundNormal");
    out.dark = out.background.lightness() < 128;
    return true;
}

QVariant portalSetting(const QString &key)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
        "org.freedesktop.portal.Settings", "Read");
    call << QStringLiteral("org.freedesktop.appearance") << key;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 200);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return {};
    QVariant value = reply.arguments().first();
    while (value.userType() == qMetaTypeId<QDBusVariant>())
        value = value.value<QDBusVariant>().variant();
    return value;
}

} // namespace

SystemColors readSystemColors()
{
    SystemColors out;
    if (readKde(out))
        return out;

    const QVariant accent = portalSetting("accent-color"); // (ddd), 0..1
    if (accent.userType() == qMetaTypeId<QDBusArgument>()) {
        const QDBusArgument argument = accent.value<QDBusArgument>();
        double r = -1, g = -1, b = -1;
        argument.beginStructure();
        argument >> r >> g >> b;
        argument.endStructure();
        if (r >= 0 && r <= 1 && g >= 0 && g <= 1 && b >= 0 && b <= 1)
            out.accent = QColor::fromRgbF(r, g, b);
    }

    const uint scheme = portalSetting("color-scheme").toUInt(); // 1 dark, 2 light
    if (scheme == 1 || scheme == 2) {
        out.dark = scheme == 1;
        return out;
    }

    // No preference from the portal: look at the GTK settings.
    const QString gtk = configFile("gtk-3.0/settings.ini");
    if (QFileInfo::exists(gtk)) {
        const QSettings file(gtk, QSettings::IniFormat);
        const QString name = file.value("Settings/gtk-theme-name").toString();
        const QString prefer = file.value("Settings/gtk-application-prefer-dark-theme").toString();
        if (!name.isEmpty())
            out.dark = name.contains("dark", Qt::CaseInsensitive) || prefer == "1"
                       || prefer == "true";
    }
    return out;
}
