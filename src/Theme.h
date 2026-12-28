// Terminal colour themes, hue/brightness adjustment and the widget stylesheet.
#pragma once
#include <QColor>
#include <QIcon>
#include <QString>
#include <QStringList>

struct Settings {
    QString fontFamily = QStringLiteral("Consolas");
    int fontSize = 14;
    QString theme = QStringLiteral("system");
    int hue = 0;
    int brightness = 100;
    int opacity = 100;
    bool beepOnIdle = false;
    bool showInputBox = false;
    bool autoHideHistory = false;
    bool blur = true;
    int uiScale = 110; // percent; the terminal font has its own size

    static Settings load();
    void save() const;
};

namespace theme {
void setUiScale(int percent);
// A length in pixels at the current UI scale.
int px(int length);
QStringList ids();
QString displayName(const QString &id);
QColor adjust(const QColor &color, int hue, int brightness);
// Re-reads the desktop's colour scheme; true if it changed since the last call.
bool refreshSystemColors();
// Colour for line icons in the current theme (set by styleSheet()).
QColor iconColor();
QColor accentColor(const Settings &s);
// A web page showing terminal output (`body` is HTML) in the theme's colours.
QString htmlPage(const QString &body, const Settings &s);
// `wanted` if it is installed, otherwise the closest available monospace font.
QString fontFamily(const QString &wanted);
// Writes a QTermWidget .colorscheme file for these settings and returns its path.
QString colorSchemeFile(const Settings &s);
QString styleSheet(const Settings &s);
// KDE colour scheme file for the title bar; empty for the System theme.
QString titleBarScheme(const Settings &s);
// `name` is one of the line icons used by the toolbar and menu.
QIcon icon(const QString &name, const QColor &color);
}
