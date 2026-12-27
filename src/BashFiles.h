// Reading ~/.bash_history and editing aliases in ~/.bashrc.
#pragma once
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace bashfiles {

struct Alias {
    QString name;
    QString command;
    int line = -1; // line in .bashrc it came from, -1 for a new alias
};

// Newest first, duplicates removed, at most `limit` entries.
QStringList recentCommands(const QString &historyPath, int limit = 50);

// Only single-line aliases with a fully quoted value are returned.
QVector<Alias> readAliases(const QString &bashrcPath);

// `original` is what readAliases() returned when the editor was opened,
// `edited` is the editor's current content. Lines that were not loaded or not
// changed are left byte for byte. A copy of the old file goes to <path>.elve-bak.
bool writeAliases(const QString &bashrcPath, const QVector<Alias> &original,
                  const QVector<Alias> &edited, QString *error);

// Deletes every occurrence of `command`, with its timestamp line if it has one.
bool removeCommand(const QString &historyPath, const QString &command, QString *error);

// Folder history: <dir>/.history is used only for folders listed in `listPath`,
// so that a .history shipped inside a downloaded project is never picked up.
QString historyFileFor(const QString &dir, const QString &listPath, const QString &fallback);
bool enableFolderHistory(const QString &dir, const QString &listPath, QString *error);

// The bash startup file that loads ~/.bashrc and switches history per folder.
bool writeShellRc(const QString &rcPath, const QString &listPath);

// Sent to an idle shell to make it re-check which history file to use.
inline const char *reloadHistorySequence = "\x1b[27;99~";

struct PackageManager {
    QString name;
    QString command; // empty if none was recognised
};
// The one install command that fits this system.
PackageManager packageManager(const QString &osReleasePath,
                              const std::function<bool(const QString &)> &hasProgram);

bool isValidAliasName(const QString &name);

// Quote a word for bash, only when it needs it.
QString shellQuote(const QString &word);

} // namespace bashfiles
