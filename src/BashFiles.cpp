#include "BashFiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

namespace bashfiles {

static const QRegularExpression &aliasLine()
{
    // indent, name, value ('...' with '\'' escapes, or "..." with \ escapes)
    static const QRegularExpression re(QStringLiteral(
        R"(^(\s*)alias\s+([^\s=]+)=('(?:[^']|'\\'')*'|"(?:[^"\\]|\\.)*")\s*$)"));
    return re;
}

static QString unquote(const QString &value)
{
    QString body = value.mid(1, value.size() - 2);
    if (value.startsWith('\''))
        return body.replace(QStringLiteral("'\\''"), QStringLiteral("'"));
    static const QRegularExpression escape(QStringLiteral(R"(\\([\\"$`]))"));
    return body.replace(escape, QStringLiteral("\\1"));
}

static QString singleQuote(QString text)
{
    return '\'' + text.replace('\'', QStringLiteral("'\\''")) + '\'';
}

QString shellQuote(const QString &word)
{
    static const QRegularExpression safe(QStringLiteral(R"(^[A-Za-z0-9._+:@/=-]+$)"));
    return safe.match(word).hasMatch() ? word : singleQuote(word);
}

bool isValidAliasName(const QString &name)
{
    static const QRegularExpression re(QStringLiteral(R"(^[A-Za-z0-9_.!%,@:+-]+$)"));
    return re.match(name).hasMatch() && !name.startsWith('-');
}

// History files can contain NUL bytes (a crash or power cut mid-write, say), and
// QString::fromUtf8 stops at the first one.
static QString historyText(QByteArray bytes)
{
    bytes.replace(QByteArray(1, '\0'), QByteArray());
    return QString::fromUtf8(bytes);
}

QStringList recentCommands(const QString &historyPath, int limit)
{
    QFile file(historyPath);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QStringList lines = historyText(file.readAll()).split('\n');
    static const QRegularExpression timestamp(QStringLiteral(R"(^#\d+$)"));

    QStringList result;
    QSet<QString> seen;
    for (int i = lines.size() - 1; i >= 0 && result.size() < limit; --i) {
        const QString &line = lines.at(i);
        if (line.trimmed().isEmpty() || timestamp.match(line).hasMatch() || seen.contains(line))
            continue;
        seen.insert(line);
        result << line;
    }
    return result;
}

bool removeCommand(const QString &historyPath, const QString &command, QString *error)
{
    QFile in(historyPath);
    if (!in.open(QIODevice::ReadOnly)) {
        *error = in.errorString();
        return false;
    }
    const QByteArray content = in.readAll();
    in.close();
    static const QRegularExpression timestamp(QStringLiteral(R"(^#\d+$)"));

    QList<QByteArray> kept;
    const QList<QByteArray> lines = content.split('\n');
    for (const QByteArray &line : lines) {
        if (historyText(line) != command) {
            kept << line;
        } else if (!kept.isEmpty()
                   && timestamp.match(QString::fromUtf8(kept.last())).hasMatch()) {
            kept.removeLast();
        }
    }
    QSaveFile out(QFileInfo(historyPath).canonicalFilePath());
    const QByteArray output = kept.join('\n');
    if (!out.open(QIODevice::WriteOnly) || out.write(output) != output.size() || !out.commit()) {
        *error = out.errorString();
        return false;
    }
    return true;
}

static QStringList enabledFolders(const QString &listPath)
{
    QFile file(listPath);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QStringList folders = QString::fromUtf8(file.readAll()).split('\n');
    folders.removeAll(QString());
    return folders;
}

QString historyFileFor(const QString &dir, const QString &listPath, const QString &fallback)
{
    const QString local = QDir(dir).filePath(".history");
    const QString real = QFileInfo(dir).canonicalFilePath();
    if (QFileInfo(local).isFile() && enabledFolders(listPath).contains(real))
        return local;
    return fallback;
}

bool enableFolderHistory(const QString &dir, const QString &listPath, QString *error)
{
    const QString real = QFileInfo(dir).canonicalFilePath();
    if (real.isEmpty() || real.contains('\n')) {
        *error = QStringLiteral("This folder cannot be used.");
        return false;
    }
    QFile history(QDir(real).filePath(".history"));
    if (!history.exists()) {
        if (!history.open(QIODevice::WriteOnly)) {
            *error = history.errorString();
            return false;
        }
        history.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    }
    if (enabledFolders(listPath).contains(real))
        return true;
    QDir().mkpath(QFileInfo(listPath).path());
    QFile list(listPath);
    if (!list.open(QIODevice::Append) || list.write(real.toUtf8() + '\n') < 0) {
        *error = list.errorString();
        return false;
    }
    return true;
}

bool writeShellRc(const QString &rcPath, const QString &listPath)
{
    QString script = QStringLiteral(R"RC(# Written by Elve Terminal at startup. Changes are overwritten.
[ -f ~/.bashrc ] && . ~/.bashrc

# Always the file the history panel reads, even if .bashrc names another one.
__elve_global=$HOME/.bash_history
__elve_list=@LIST@

__elve_target() {
    __elve_file=$__elve_global
    [[ -f $PWD/.history && -r $__elve_list ]] || return 0
    local dir
    while IFS= read -r dir; do
        if [[ $dir -ef $PWD ]]; then __elve_file=$PWD/.history; return 0; fi
    done < "$__elve_list"
}

__elve_history() {
    local status=$?
    # Name the files: other prompt tools may change HISTFILE behind our back.
    history -a "$__elve_current"
    __elve_target
    if [[ $__elve_file != "$__elve_current" ]]; then
        __elve_current=$__elve_file
        history -c
        history -r "$__elve_current"
    fi
    HISTFILE=$__elve_current
    return $status
}

# Bash loads HISTFILE itself once this file has run.
__elve_target
__elve_current=$__elve_file
HISTFILE=$__elve_current
bind -x '"\e[27;99~": __elve_history'

if [[ $(declare -p PROMPT_COMMAND 2>/dev/null) == "declare -a"* ]]; then
    PROMPT_COMMAND=(__elve_history "${PROMPT_COMMAND[@]}")
else
    PROMPT_COMMAND="__elve_history${PROMPT_COMMAND:+$'\n'$PROMPT_COMMAND}"
fi
)RC");
    script.replace("@LIST@", singleQuote(listPath));
    QDir().mkpath(QFileInfo(rcPath).path());
    QSaveFile out(rcPath);
    const QByteArray data = script.toUtf8();
    return out.open(QIODevice::WriteOnly) && out.write(data) == data.size() && out.commit();
}

PackageManager packageManager(const QString &osReleasePath,
                              const std::function<bool(const QString &)> &hasProgram)
{
    // ID, then ID_LIKE for derivatives (Manjaro is like arch, Mint like ubuntu, ...).
    QString id, like;
    QFile file(osReleasePath);
    if (file.open(QIODevice::ReadOnly)) {
        const QStringList lines = QString::fromUtf8(file.readAll()).split('\n');
        for (const QString &line : lines) {
            QString value = line.section('=', 1).trimmed();
            value.remove('"').remove('\'');
            if (line.startsWith("ID="))
                id = value;
            else if (line.startsWith("ID_LIKE="))
                like = value;
        }
    }
    const PackageManager yay{"yay", "yay -S"}, pacman{"pacman", "sudo pacman -S"},
        apt{"apt", "sudo apt install"}, dnf{"dnf", "sudo dnf install"},
        zypper{"zypper", "sudo zypper install"};

    const QStringList family = (id + ' ' + like).split(' ');
    for (const QString &os : family) {
        if (os == "arch")
            return hasProgram("yay") ? yay : pacman; // yay also covers the AUR
        if (os == "debian" || os == "ubuntu")
            return apt;
        if (os == "fedora" || os == "rhel")
            return dnf;
        if (os.contains("suse"))
            return zypper;
    }
    // Unknown system: whatever is installed.
    for (const PackageManager &m : {yay, pacman, apt, dnf, zypper}) {
        if (hasProgram(m.name))
            return m;
    }
    return {};
}

QVector<Alias> readAliases(const QString &bashrcPath)
{
    QVector<Alias> result;
    QFile file(bashrcPath);
    if (!file.open(QIODevice::ReadOnly))
        return result;
    const QList<QByteArray> lines = file.readAll().split('\n');
    for (int i = 0; i < lines.size(); ++i) {
        const auto m = aliasLine().match(QString::fromUtf8(lines.at(i)));
        if (m.hasMatch())
            result.push_back({m.captured(2), unquote(m.captured(3)), i});
    }
    return result;
}

bool writeAliases(const QString &bashrcPath, const QVector<Alias> &original,
                  const QVector<Alias> &edited, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };

    // Write through a symlinked .bashrc (dotfile repos) instead of replacing it.
    const QFileInfo info(bashrcPath);
    const QString path = info.exists() ? info.canonicalFilePath() : bashrcPath;

    QByteArray content;
    QFile in(path);
    if (in.exists()) {
        if (!in.open(QIODevice::ReadOnly))
            return fail(in.errorString());
        content = in.readAll();
        in.close();
    }
    QList<QByteArray> lines = content.split('\n');

    // The file may have changed since the editor was opened.
    for (const Alias &a : original) {
        const auto m = a.line < lines.size()
            ? aliasLine().match(QString::fromUtf8(lines.at(a.line)))
            : QRegularExpressionMatch();
        if (!m.hasMatch() || m.captured(2) != a.name || unquote(m.captured(3)) != a.command)
            return fail(QStringLiteral(".bashrc changed on disk. Reopen the alias editor and try again."));
    }

    QList<QByteArray> added;
    for (const Alias &a : edited) {
        if (a.line < 0)
            added << QStringLiteral("alias %1=%2").arg(a.name, singleQuote(a.command)).toUtf8();
    }

    for (const Alias &old : original) {
        const Alias *now = nullptr;
        for (const Alias &a : edited) {
            if (a.line == old.line)
                now = &a;
        }
        if (now && now->name == old.name && now->command == old.command)
            continue;
        const QString indent = aliasLine().match(QString::fromUtf8(lines.at(old.line))).captured(1);
        // A removed alias becomes ':' so that an if/then block never ends up empty.
        const QString replacement = now
            ? indent + QStringLiteral("alias %1=%2").arg(now->name, singleQuote(now->command))
            : indent + ':';
        lines[old.line] = replacement.toUtf8();
    }

    QByteArray output = lines.join('\n');
    if (!added.isEmpty()) {
        if (!output.isEmpty() && !output.endsWith('\n'))
            output += '\n';
        output += added.join('\n') + '\n';
    }
    if (output == content)
        return true;

    if (!content.isEmpty()) {
        const QString backup = path + QStringLiteral(".elve-bak");
        QFile::remove(backup);
        if (!QFile::copy(path, backup))
            return fail(QStringLiteral("Could not create the backup %1").arg(backup));
    }

    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(output) != output.size() || !out.commit())
        return fail(out.errorString());
    return true;
}

} // namespace bashfiles
