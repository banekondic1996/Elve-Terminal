#include "Theme.h"

#include "SystemColors.h"
#include <QFile>
#include <QFontInfo>
#include <QMap>
#include <cmath>
#include <QPainter>
#include <QRegularExpression>
#include <QSettings>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QTextStream>

Settings Settings::load()
{
    Settings s;
    QSettings q;
    s.fontFamily = q.value("fontFamily", s.fontFamily).toString();
    s.fontSize = qBound(10, q.value("fontSize", s.fontSize).toInt(), 24);
    // Earlier versions saved their defaults under other keys; keep only real choices.
    const QString oldTheme = q.value("theme").toString();
    if (!oldTheme.isEmpty() && oldTheme != "github-dark")
        s.theme = oldTheme;
    s.theme = q.value("colorTheme", s.theme).toString();
    s.hue = qBound(0, q.value("colorHue", s.hue).toInt(), 360);
    s.brightness = qBound(50, q.value("brightness", s.brightness).toInt(), 150);
    s.opacity = qBound(50, q.value("bgOpacity", s.opacity).toInt(), 100);
    s.beepOnIdle = q.value("beepOnIdle", s.beepOnIdle).toBool();
    s.showInputBox = q.value("showInputBox", s.showInputBox).toBool();
    s.autoHideHistory = q.value("autoHideHistory", s.autoHideHistory).toBool();
    s.blur = q.value("blur", s.blur).toBool();
    const int oldScale = q.value("interfaceScale", 120).toInt();
    if (oldScale != 120)
        s.uiScale = oldScale;
    s.uiScale = qBound(75, q.value("uiZoom", s.uiScale).toInt(), 200);
    if (!theme::ids().contains(s.theme))
        s.theme = Settings().theme;
    return s;
}

void Settings::save() const
{
    QSettings q;
    q.setValue("fontFamily", fontFamily);
    q.setValue("fontSize", fontSize);
    q.setValue("colorTheme", theme);
    q.setValue("colorHue", hue);
    q.setValue("brightness", brightness);
    q.setValue("bgOpacity", opacity);
    q.setValue("beepOnIdle", beepOnIdle);
    q.setValue("showInputBox", showInputBox);
    q.setValue("autoHideHistory", autoHideHistory);
    q.setValue("blur", blur);
    q.setValue("uiZoom", uiScale);
}

namespace theme {
namespace {

struct Palette {
    const char *id;
    const char *name;
    const char *background;
    const char *foreground;
    const char *normal[8];
    const char *bright[8];
    const char *panel = nullptr;  // top bar and side panels, if not derived
    const char *accent = nullptr; // highlights, if not the blue above
};

const Palette palettes[] = {
    {"github-dark", "GitHub Dark", "#0d1117", "#c9d1d9",
     {"#484f58", "#ff7b72", "#3fb950", "#d29922", "#58a6ff", "#bc8cff", "#39c5cf", "#b1bac4"},
     {"#6e7681", "#ffa198", "#56d364", "#e3b341", "#79c0ff", "#d2a8ff", "#56d4dd", "#f0f6fc"}},
    {"dracula", "Dracula", "#282a36", "#f8f8f2",
     {"#21222c", "#ff5555", "#50fa7b", "#f1fa8c", "#bd93f9", "#ff79c6", "#8be9fd", "#f8f8f2"},
     {"#6272a4", "#ff6e6e", "#69ff94", "#ffffa5", "#d6acff", "#ff92df", "#a4ffff", "#ffffff"}},
    {"monokai", "Monokai", "#272822", "#f8f8f2",
     {"#272822", "#f92672", "#a6e22e", "#f4bf75", "#66d9ef", "#ae81ff", "#a1efe4", "#f8f8f2"},
     {"#75715e", "#f92672", "#a6e22e", "#f4bf75", "#66d9ef", "#ae81ff", "#a1efe4", "#f9f8f5"}},
    {"solarized-dark", "Solarized Dark", "#002b36", "#839496",
     {"#073642", "#dc322f", "#859900", "#b58900", "#268bd2", "#d33682", "#2aa198", "#eee8d5"},
     {"#002b36", "#cb4b16", "#586e75", "#657b83", "#839496", "#6c71c4", "#93a1a1", "#fdf6e3"}},
    {"nord", "Nord", "#2e3440", "#d8dee9",
     {"#3b4252", "#bf616a", "#a3be8c", "#ebcb8b", "#81a1c1", "#b48ead", "#88c0d0", "#e5e9f0"},
     {"#4c566a", "#bf616a", "#a3be8c", "#ebcb8b", "#81a1c1", "#b48ead", "#8fbcbb", "#eceff4"}},
    // Black on yellow. Bold text (the prompt, folder names) stays near black.
    {"banana", "Banana", "#ffe100", "#111111",
     {"#3a3f45", "#a51d16", "#3cb371", "#6b5200", "#6fc6dc", "#7b2d8b", "#00695c", "#4a4a4a"},
     {"#2b2f33", "#8c100b", "#14532d", "#4a3800", "#111111", "#4a1259", "#004d40", "#111111"},
     "#efd100", "#111111"},
};

// Terminal colours that stay readable on a light system background.
const Palette lightPalette = {"light", "Light", "#ffffff", "#1f2328",
    {"#24292f", "#cf222e", "#116329", "#4d2d00", "#0969da", "#8250df", "#1b7c83", "#6e7781"},
    {"#57606a", "#a40e26", "#1a7f37", "#633c01", "#218bff", "#a475f9", "#3192aa", "#8c959f"}};

const Palette &find(const QString &id)
{
    for (const Palette &p : palettes) {
        if (id == QLatin1String(p.id))
            return p;
    }
    return palettes[0];
}

SystemColors &system()
{
    static SystemColors colors = readSystemColors();
    return colors;
}

QColor mix(const QColor &a, const QColor &b, qreal amount)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * amount,
                            a.greenF() + (b.greenF() - a.greenF()) * amount,
                            a.blueF() + (b.blueF() - a.blueF()) * amount);
}

// Everything a theme defines, before hue and brightness.
struct Colors {
    QColor background, foreground, panel, accent;
    const Palette *ansi;
};

Colors colorsFor(const QString &id)
{
    Colors c;
    if (id != "system") {
        c.ansi = &find(id);
        c.background = QColor(c.ansi->background);
        c.foreground = QColor(c.ansi->foreground);
        c.accent = QColor(c.ansi->accent ? c.ansi->accent : c.ansi->normal[4]);
        if (c.ansi->panel)
            c.panel = QColor(c.ansi->panel);
    } else {
        const SystemColors &s = system();
        c.ansi = s.dark ? &palettes[0] : &lightPalette;
        c.background = s.background.isValid() ? s.background : QColor(c.ansi->background);
        c.foreground = s.foreground.isValid() ? s.foreground : QColor(c.ansi->foreground);
        c.panel = s.panel;
        c.accent = s.accent.isValid() ? s.accent : QColor(c.ansi->normal[4]);
    }
    if (!c.panel.isValid())
        c.panel = mix(c.background, c.foreground, 0.05);
    return c;
}

QColor currentIconColor("#8b949e");

} // namespace

QStringList ids()
{
    QStringList result{"system"};
    for (const Palette &p : palettes)
        result << p.id;
    return result;
}

static int uiScale = 110;

void setUiScale(int percent) { uiScale = percent; }
int px(int length) { return qMax(length ? 1 : 0, qRound(length * uiScale / 100.0)); }

QString displayName(const QString &id) { return id == "system" ? "System" : find(id).name; }

bool refreshSystemColors()
{
    const SystemColors now = readSystemColors();
    if (now == system())
        return false;
    system() = now;
    return true;
}

QColor iconColor() { return currentIconColor; }

QColor accentColor(const Settings &s)
{
    return adjust(colorsFor(s.theme).accent, s.hue, 100);
}

QColor adjust(const QColor &color, int hue, int brightness)
{
    const qreal h = color.hslHueF(); // -1 for greys
    const qreal turned = h < 0 ? 0 : std::fmod(h + hue / 360.0, 1.0);
    const qreal light = qBound(0.0, color.lightnessF() * brightness / 100.0, 1.0);
    return QColor::fromHslF(turned, h < 0 ? 0 : color.hslSaturationF(), light);
}

QString fontFamily(const QString &wanted)
{
    for (const QString &name : {wanted, QStringLiteral("Inconsolata"),
                                QStringLiteral("JetBrains Mono"), QStringLiteral("DejaVu Sans Mono")}) {
        if (QFontInfo(QFont(name)).family().compare(name, Qt::CaseInsensitive) == 0)
            return name;
    }
    return QStringLiteral("monospace");
}

QString colorSchemeFile(const Settings &s)
{
    static QTemporaryDir dir;
    const Colors colors = colorsFor(s.theme);
    // The name must be unique per combination: QTermWidget caches schemes by name.
    const QString path = dir.filePath(
        QStringLiteral("elve-%1-%2-%3-%4-%5.colorscheme")
            .arg(s.theme).arg(s.hue).arg(s.brightness)
            .arg(colors.background.name().mid(1), colors.foreground.name().mid(1)));
    if (QFile::exists(path))
        return path;

    const Palette &p = *colors.ansi;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return QStringLiteral("Linux");
    QTextStream out(&file);
    const auto entry = [&](const QString &key, const QColor &color) {
        const QColor c = adjust(color, s.hue, s.brightness);
        out << '[' << key << "]\nColor=" << c.red() << ',' << c.green() << ',' << c.blue() << "\n\n";
    };
    for (const char *suffix : {"", "Intense", "Faint"}) {
        const bool intense = QLatin1String(suffix) == QLatin1String("Intense");
        entry(QStringLiteral("Background") + suffix, colors.background);
        entry(QStringLiteral("Foreground") + suffix, colors.foreground);
        for (int i = 0; i < 8; ++i)
            entry(QStringLiteral("Color%1%2").arg(i).arg(suffix), QColor(intense ? p.bright[i] : p.normal[i]));
    }
    out << "[General]\nDescription=Elve\nOpacity=1\n";
    return path;
}

QString titleBarScheme(const Settings &s)
{
    if (s.theme == "system")
        return {}; // the desktop's own title bar already matches
    static QTemporaryDir dir;
    const Colors colors = colorsFor(s.theme);
    const QColor panel = adjust(colors.panel, s.hue, s.brightness);
    const QColor text = adjust(colors.foreground, s.hue, s.brightness);
    const QString path = dir.filePath(
        QStringLiteral("elve-%1-%2.colors").arg(panel.name().mid(1), text.name().mid(1)));
    if (QFile::exists(path))
        return path;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return {};
    const auto rgb = [](const QColor &c) {
        return QStringLiteral("%1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue());
    };
    QTextStream out(&file);
    out << "[General]\nName=Elve Terminal\n\n[WM]\n";
    for (const char *state : {"active", "inactive"})
        out << state << "Background=" << rgb(panel) << '\n'
            << state << "Foreground=" << rgb(text) << '\n';
    for (const char *group : {"Header", "Window"})
        out << "\n[Colors:" << group << "]\nBackgroundNormal=" << rgb(panel)
            << "\nForegroundNormal=" << rgb(text) << '\n';
    return path;
}

QString htmlPage(const QString &body, const Settings &s)
{
    const Colors colors = colorsFor(s.theme);
    QString page = QStringLiteral(
        "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
        "<title>Terminal output</title>\n<style>\n"
        "body { margin: 0; padding: 16px; background: @bg; color: @fg; }\n"
        "pre { margin: 0; white-space: pre; line-height: 1.25; font-size: @sizepx;\n"
        "      font-family: \"@font\", Consolas, \"DejaVu Sans Mono\", monospace; }\n"
        "</style>\n</head>\n<body>\n<pre>");
    page.replace("@bg", adjust(colors.background, s.hue, s.brightness).name());
    page.replace("@fg", adjust(colors.foreground, s.hue, s.brightness).name());
    page.replace("@size", QString::number(s.fontSize));
    page.replace("@font", fontFamily(s.fontFamily));
    return page + body + "</pre>\n</body>\n</html>\n"; // body last: it may contain "@..."
}

QString styleSheet(const Settings &s)
{
    const Colors colors = colorsFor(s.theme);
    const QColor background = adjust(colors.background, s.hue, s.brightness);
    const QColor foreground = adjust(colors.foreground, s.hue, s.brightness);
    const QColor panel = adjust(colors.panel, s.hue, s.brightness);
    // Themes with their own panel colour (Banana) keep icons and labels solid.
    const bool solid = colors.ansi && colors.ansi->panel;
    const QColor muted = solid ? foreground : mix(background, foreground, 0.68);
    currentIconColor = muted;

    QString css = QStringLiteral(R"(
QLabel, QPushButton, QToolButton, QLineEdit, QComboBox, QCheckBox, QMenu, QTabBar, QMessageBox {
    color: @text; font-family: "@font"; font-size: 14px; }
#topBar { background: @panel; border-bottom: 2px solid @line; }
QTabBar { background: transparent; }
QTabBar::tab { background: @base; color: @idletab; border: none; border-bottom: 2px solid transparent;
    border-top-left-radius: 4px; border-top-right-radius: 4px; padding: 0 6px 0 10px; margin: 3px 2px 0 0;
    height: 34px; min-width: 100px; max-width: 200px; font-size: 12px; }
QTabBar::tab:selected { color: @activetab; border-bottom: 2px solid @accent; }
QTabBar::tab:hover:!selected { color: @text; background: @panel; }
QToolButton { background: transparent; border: none; border-radius: 4px; padding: 6px 8px; color: @muted; }
QToolButton:hover { background: @line; color: @accent; }
QToolButton:checked { color: @accent; background: @line; }
SearchBar { background: @panel; color: @text; }
QTreeView, QListView, QHeaderView::section { background: @base; color: @text; border: none;
    selection-background-color: @accent; selection-color: @base; }
QToolButton#password[saved="true"] { background: #238636; }
QToolButton#closeTab { padding: 0; border-radius: 4px; }
QToolButton#closeTab:hover { background: #da3633; }
QToolButton#closeTab:pressed { background: #f85149; }
QToolButton#closePane { padding: 0; border-radius: 4px; background: @line; }
QToolButton#closePane:hover { background: #da3633; }
QToolButton#closePane:pressed { background: #f85149; }
QToolButton#arrow { padding: 0; border-radius: 3px; background: @line; }
QToolButton#arrow:hover { background: @border; }
QToolButton#arrow:disabled { background: transparent; }
QPushButton#historyButton { background: transparent; border: none; border-radius: 4px; color: @muted;
    padding: 0 12px; font-size: 13px; }
QPushButton#historyButton:hover, QPushButton#historyButton:checked { background: @line; color: @accent; }
#edgeStrip { background: @line; }
#edgeStrip:hover { background: @accent; }
#grip:hover { background: @accent; }
#historyRow { background: @base; border: 1px solid @line; border-radius: 6px; }
#historyRow:hover { border-color: @accent; }
#historyRow QLabel { color: @accent; }
QSplitter::handle { background: @border; }
#mainSplitter::handle { background: @line; }
#mainSplitter::handle:hover { background: @accent; }
#sidePanel { background: @panel; border-left: 2px solid @line; }
#header { background: @base; border-bottom: 1px solid @line; }
#page { background: @panel; }
QScrollArea, QScrollArea > QWidget > QWidget { background: @panel; border: none; }
QLineEdit, QComboBox { background: @base; border: 1px solid @border; border-radius: 6px; padding: 7px;
    selection-background-color: @accent; selection-color: @base; }
QLineEdit:focus, QComboBox:focus { border-color: @accent; }
QComboBox QAbstractItemView { background: @panel; border: 1px solid @border; }
QSlider { min-height: 18px; }
QSlider::groove:horizontal { height: 6px; background: @border; border-radius: 3px; }
QSlider::handle:horizontal { width: 16px; margin: -5px 0; border-radius: 8px; background: @accent; }
QCheckBox::indicator { width: 14px; height: 14px; border: 1px solid @muted; border-radius: 3px; }
QCheckBox::indicator:checked { background: @accent; }
QPushButton { background: @line; border: 1px solid @border; border-radius: 6px; padding: 9px 18px; }
QPushButton:hover { background: @border; }
QPushButton#primary { background: #238636; border-color: #238636; color: white; }
QPushButton#danger { background: #da3633; border-color: #da3633; color: white; padding: 7px 12px; }
QMenu { background: @panel; border: 1px solid @border; padding: 6px; }
QMenu::item { padding: 8px 24px 8px 12px; border-radius: 4px; }
QMenu::item:selected { background: @line; color: @accent; }
QMenu::item:disabled { color: @border; }
#subtitle { color: @muted; font-size: 12px; }
#title { font-size: 15px; font-weight: 600; }
QMenu::separator { height: 1px; background: @line; margin: 6px 0; }
QMenu::icon { padding-left: 8px; }
#inputBar { background: @panel; border-top: 2px solid @line; }
QDialog, QMessageBox { background: @panel; }
QScrollBar:vertical { background: @base; width: 12px; margin: 0; }
QScrollBar::handle:vertical { background: @border; border-radius: 4px; min-height: 24px; margin: 2px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }
)");

    css.replace("@font", fontFamily(s.fontFamily));
    css.replace("@text", foreground.name());
    css.replace("@muted", muted.name());
    // The open tab has the strongest text there is; the others are dimmed.
    css.replace("@activetab", background.lightness() < 128 ? "#ffffff" : "#000000");
    css.replace("@idletab", mix(background, foreground, 0.55).name());
    css.replace("@accent", accentColor(s).name());
    css.replace("@panel", panel.name());
    css.replace("@base", background.name());
    css.replace("@line", mix(background, foreground, 0.10).name());
    css.replace("@border", mix(background, foreground, 0.18).name());
    // Scale every length in the sheet.
    static const QRegularExpression length(QStringLiteral(R"((\d+)px)"));
    QString scaled;
    int copied = 0;
    for (auto it = length.globalMatch(css); it.hasNext();) {
        const auto match = it.next();
        scaled += css.mid(copied, match.capturedStart() - copied)
                  + QString::number(px(match.captured(1).toInt())) + "px";
        copied = match.capturedEnd();
    }
    return scaled + css.mid(copied);
}

QIcon icon(const QString &name, const QColor &color)
{
    static const QMap<QString, QString> shapes = {
        {"lock", R"(<rect x="3" y="11" width="18" height="11" rx="2"/><path d="M7 11V7a5 5 0 0110 0v4"/>)"},
        {"trash", R"(<path d="M3 6h18M19 6v14a2 2 0 01-2 2H7a2 2 0 01-2-2V6m3 0V4a2 2 0 012-2h4a2 2 0 012 2v2"/>)"},
        {"clear", R"(<path d="M18 6L6 18M6 6l12 12"/>)"},
        {"kill", R"(<circle cx="12" cy="12" r="10"/><path d="M15 9l-6 6M9 9l6 6"/>)"},
        {"history", R"(<path d="M3 12a9 9 0 019-9 9.75 9.75 0 016.74 2.74L21 8"/><path d="M21 3v5h-5"/><path d="M21 12a9 9 0 01-9 9 9.75 9.75 0 01-6.74-2.74L3 16"/><path d="M3 21v-5h5"/>)"},
        {"menu", R"(<circle cx="12" cy="12" r="1"/><circle cx="12" cy="5" r="1"/><circle cx="12" cy="19" r="1"/>)"},
        {"add", R"(<path d="M12 5v14M5 12h14"/>)"},
        {"left", R"(<path d="M15 5l-7 7 7 7"/>)"},
        {"right", R"(<path d="M9 5l7 7-7 7"/>)"},
        {"file", R"(<path d="M14 2H6a2 2 0 00-2 2v16a2 2 0 002 2h12a2 2 0 002-2V8zM14 2v6h6M12 12v6M9 15h6"/>)"},
        {"up", R"(<path d="M5 15l7-7 7 7"/>)"},
        {"down", R"(<path d="M5 9l7 7 7-7"/>)"},
        {"save", R"(<path d="M19 21H5a2 2 0 01-2-2V5a2 2 0 012-2h11l5 5v11a2 2 0 01-2 2zM17 21v-8H7v8M7 3v5h8"/>)"},
        {"window", R"(<rect x="3" y="3" width="18" height="18" rx="2"/>)"},
        {"edit", R"(<path d="M11 4H4a2 2 0 00-2 2v14a2 2 0 002 2h14a2 2 0 002-2v-7"/><path d="M18.5 2.5a2.12 2.12 0 013 3L12 15l-4 1 1-4z"/>)"},
        {"settings", R"(<circle cx="12" cy="12" r="3"/><path d="M12 1v6m0 6v6M5.6 5.6l4.2 4.2m4.4 4.4l4.2 4.2M1 12h6m6 0h6M5.6 18.4l4.2-4.2m4.4-4.4l4.2-4.2"/>)"},
    };
    const QByteArray svg = QStringLiteral(
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%1' "
        "stroke-width='2' stroke-linecap='round'>%2</svg>").arg(color.name(), shapes.value(name)).toUtf8();
    QSvgRenderer renderer(svg);
    QPixmap pixmap(96, 96); // large enough for a 200% UI
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter);
    return QIcon(pixmap);
}

} // namespace theme
