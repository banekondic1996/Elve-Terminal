#include "BashFiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>

using namespace bashfiles;

#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static void put(const QString &path, const QByteArray &data)
{
    QFile f(path);
    CHECK(f.open(QIODevice::WriteOnly));
    f.write(data);
}

static QByteArray get(const QString &path)
{
    QFile f(path);
    CHECK(f.open(QIODevice::ReadOnly));
    return f.readAll();
}

int main()
{
    QTemporaryDir dir;
    const QString rc = dir.filePath("bashrc");
    const QByteArray start =
        "# comment\n"
        "if true; then\n"
        "    alias ls='ls --color=auto'\n"
        "fi\n"
        "alias keep=\"echo $HOME\"\n"
        "alias bare=ls\n"
        "alias two='a' other='b'\n"
        "alias gs='git status'\n";
    put(rc, start);

    const auto loaded = readAliases(rc);
    CHECK(loaded.size() == 3);
    QString error;

    // Saving without edits changes nothing.
    CHECK(writeAliases(rc, loaded, loaded, &error));
    CHECK(get(rc) == start);

    // Remove the indented one, edit the last one, add one with a quote in it.
    auto edited = loaded;
    edited.removeFirst();
    edited[1].command = "git status -sb";
    edited.push_back({"say", "echo 'hi'", -1});
    CHECK(writeAliases(rc, loaded, edited, &error));
    CHECK(get(rc) ==
        "# comment\n"
        "if true; then\n"
        "    :\n"
        "fi\n"
        "alias keep=\"echo $HOME\"\n"
        "alias bare=ls\n"
        "alias two='a' other='b'\n"
        "alias gs='git status -sb'\n"
        "alias say='echo '\\''hi'\\'''\n");
    CHECK(get(rc + ".elve-bak") == start);
    CHECK(readAliases(rc).last().command == "echo 'hi'");

    // Refuses to write when the file changed underneath the editor.
    CHECK(!writeAliases(rc, loaded, edited, &error));

    const QString history = dir.filePath("history");
    put(history, "a\n#1700000000\nb\n\na\nc\n");
    CHECK(recentCommands(history) == QStringList({"c", "a", "b"}));
    CHECK(recentCommands(history, 1) == QStringList({"c"}));

    QString e;
    put(history, "a\n#1700000000\nb\n\na\nc\n");
    CHECK(removeCommand(history, "b", &e));
    CHECK(get(history) == "a\n\na\nc\n");
    CHECK(removeCommand(history, "a", &e));
    CHECK(get(history) == "\nc\n");

    // NUL bytes (left by a crash mid-write) must not hide what comes after them.
    const QByteArray nuls("first\ncd /some/\0\0\0folder\n\0\0\0\0\nlast\n", 35);
    put(history, nuls);
    CHECK(recentCommands(history) == QStringList({"last", "cd /some/folder", "first"}));
    CHECK(removeCommand(history, "first", &e));
    CHECK(get(history) == nuls.mid(6)); // other lines are left byte for byte
    CHECK(removeCommand(history, "cd /some/folder", &e));
    CHECK(recentCommands(history) == QStringList({"last"}));

    // A .history file is ignored until the folder has been enabled.
    const QString list = dir.filePath("cfg/dirs");
    const QString project = QFileInfo(dir.path()).canonicalFilePath() + "/project";
    CHECK(QDir().mkpath(project));
    put(project + "/.history", "planted\n");
    CHECK(historyFileFor(project, list, "global") == "global");
    CHECK(enableFolderHistory(project, list, &e));
    CHECK(historyFileFor(project, list, "global") == project + "/.history");
    CHECK(get(project + "/.history") == "planted\n");

    const QString os = dir.filePath("os-release");
    const auto none = [](const QString &) { return false; };
    const auto withYay = [](const QString &p) { return p == "yay"; };
    put(os, "NAME=\"Arch Linux\"\nID=arch\n");
    CHECK(packageManager(os, none).command == "sudo pacman -S");
    CHECK(packageManager(os, withYay).command == "yay -S");
    put(os, "ID=linuxmint\nID_LIKE=\"ubuntu debian\"\n");
    CHECK(packageManager(os, withYay).command == "sudo apt install");
    put(os, "ID=fedora\n");
    CHECK(packageManager(os, none).name == "dnf");
    put(os, "ID=something\n");
    CHECK(packageManager(os, none).command.isEmpty());

    CHECK(shellQuote("firefox") == "firefox");
    CHECK(shellQuote("x;rm") == "'x;rm'");
    std::puts("ok");
    return 0;
}
