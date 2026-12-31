#include "pch.h"

#include <QQuickStyle>
#include <shellapi.h>

#include "engine.h"
#include "ipc.h"
#include "shell.h"
#include "system.h"

Q_IMPORT_QML_PLUGIN(WinshellPlugin)

static const QString HELP = QStringLiteral(R"(winshell %1

winshell [options]             Run a shell
winshell init [name]           Write the default shell to a folder of your own
winshell reload                Load the files again
winshell kill                  End the running shell
winshell list                  Shells that are running
winshell log [-f]              What it printed, -f waits for more
winshell ipc show              Functions the running shell offers
winshell ipc call <target> <function> [arguments]
winshell ipc get <target> <property>
winshell autostart [on|off]    Start with Windows

Options go before the command:
  -c, --config <name>   ~/.config/winshell/<name>/shell.qml
  -p, --path <path>     A file, or a folder with shell.qml in it
  -d, --daemonize       Leave the terminal
      --no-watch        Don't reload when a file changes
      --version
Without -c or -p it is ~/.config/winshell/shell.qml.
)");

static void print(DWORD stream, const QString& text) {
    const HANDLE out = GetStdHandle(stream);
    DWORD mode, done;
    if (GetConsoleMode(out, &mode)) {
        WriteConsoleW(out, text.utf16(), DWORD(text.size()), &done, nullptr);
    } else {
        const QByteArray bytes = text.toUtf8();
        WriteFile(out, bytes.constData(), DWORD(bytes.size()), &done, nullptr);
    }
}

static int fail(const QString& text) {
    print(STD_ERROR_HANDLE, text + u'\n');
    return 1;
}

static QString configs() {
    return QDir::homePath() + QStringLiteral("/.config/winshell");
}

/// Of the file, so the same shell can't run twice and keeps its data.
static QString idOf(const QString& file) {
    const QFileInfo info(file);
    const QString path = info.exists() ? info.canonicalFilePath() : info.absoluteFilePath();
    const QByteArray hash = QCryptographicHash::hash(path.toLower().toUtf8(), QCryptographicHash::Sha1).toHex().left(8);
    return QFileInfo(path).dir().dirName() + u'-' + QString::fromLatin1(hash);
}

static QString pipeOf(const QString& id) {
    return QStringLiteral("winshell-") + id;
}

static QString logOf(const QString& id) {
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/winshell/log/");
    QDir().mkpath(folder);
    return folder + id + QStringLiteral(".txt");
}

/// Ids of the shells that run.
static QStringList running() {
    QStringList ids;
    WIN32_FIND_DATAW found;
    const HANDLE search = FindFirstFileW(L"\\\\.\\pipe\\*", &found);
    if (search == INVALID_HANDLE_VALUE) return ids;
    do {
        const QString name = QString::fromWCharArray(found.cFileName);
        if (name.startsWith(pipeOf({})) && !ids.contains(name.mid(pipeOf({}).size()))) ids.append(name.mid(pipeOf({}).size()));
    } while (FindNextFileW(search, &found));
    FindClose(search);
    return ids;
}

// Log

static QFile logFile;
static QString shellUrl;

static void write(QtMsgType type, const QMessageLogContext& context, const QString& given) {
    static QMutex mutex;
    const QMutexLocker lock(&mutex);
    static const QHash<QtMsgType, QString> names{{QtDebugMsg, "debug"}, {QtInfoMsg, "info "}, {QtWarningMsg, "warn "}, {QtCriticalMsg, "error"}, {QtFatalMsg, "fatal"}};
    QString message = given;
    // Qt puts the place in front of its own messages, but not of console.log().
    if (const QString file = QString::fromUtf8(context.file); file.startsWith(u"file:") && !given.startsWith(file)) message = QStringLiteral("%1:%2: %3").arg(file).arg(context.line).arg(given);
    message.replace(shellUrl, QString());
    const QString line = QStringLiteral("%1 %2 %3\n").arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")), names.value(type), message);
    print(STD_ERROR_HANDLE, line);
    logFile.write(line.toUtf8());
    logFile.flush();
}

static int showLog(const QString& id, bool follow) {
    QFile file(logOf(id));
    if (!file.open(QIODevice::ReadOnly)) return fail(QStringLiteral("There is no log yet"));
    do {
        print(STD_OUTPUT_HANDLE, QString::fromUtf8(file.readAll()));
        if (follow) Sleep(200);
        // Started again
        if (file.size() < file.pos()) file.seek(0);
    } while (follow);
    return 0;
}

// Commands

static int init(const QString& name) {
    const QString folder = name.isEmpty() ? configs() : configs() + u'/' + name;
    if (QFile::exists(folder + QStringLiteral("/shell.qml"))) return fail(QStringLiteral("There is a shell in %1 already").arg(QDir::toNativeSeparators(folder)));
    // In the build folder it is one level up.
    const QString here = QCoreApplication::applicationDirPath(), from = QDir::cleanPath(here + (QFile::exists(here + QStringLiteral("/shell/shell.qml")) ? QStringLiteral("/shell") : QStringLiteral("/../shell")));
    if (!QFile::exists(from + QStringLiteral("/shell.qml"))) return fail(QStringLiteral("The folder shell next to winshell.exe is missing"));
    for (QDirIterator it(from, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
        const QString file = it.next(), to = folder + file.mid(from.size());
        QDir().mkpath(QFileInfo(to).absolutePath());
        if (!QFile::copy(file, to)) return fail(QStringLiteral("Could not write %1").arg(QDir::toNativeSeparators(to)));
    }
    // Lets editors complete and check the types of winshell.
    QFile hints(folder + QStringLiteral("/.qmlls.ini"));
    if (hints.open(QIODevice::WriteOnly)) hints.write(QStringLiteral("[General]\nno-cmake-calls=true\nbuildDir=\"%1/qml\"\nimportPaths=\"%1/qml\"\n").arg(QCoreApplication::applicationDirPath()).toUtf8());
    print(STD_OUTPUT_HANDLE, QStringLiteral("Wrote %1\nRun it with: winshell%2\n").arg(QDir::toNativeSeparators(folder), name.isEmpty() ? QString() : QStringLiteral(" -c ") + name));
    return 0;
}

static int autostart(const QString& what, const QString& file) {
    if (what.isEmpty()) {
        const QString now = Global::autostartCommand();
        print(STD_OUTPUT_HANDLE, (now.isEmpty() ? QStringLiteral("off") : QStringLiteral("on: ") + now) + u'\n');
        return 0;
    }
    if (what != u"on" && what != u"off") return fail(QStringLiteral("winshell autostart on, or off"));
    const QString program = QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + QStringLiteral("/winshellw.exe"));
    return Global::setAutostartCommand(what == u"on" ? QStringLiteral("\"%1\" -p \"%2\"").arg(program, QDir::toNativeSeparators(file)) : QString()) ? 0 : fail(QStringLiteral("Could not write to the registry"));
}

static int command(const QStringList& words, QString id, bool picked, const QString& file) {
    const QString what = words[0];
    if (what == u"help") return print(STD_OUTPUT_HANDLE, HELP.arg(QStringLiteral(WINSHELL_VERSION))), 0;
    if (what == u"init") return init(words.value(1));
    if (what == u"autostart") return autostart(words.value(1), file);
    const QStringList live = running();
    QJsonObject reply;
    if (what == u"list") {
        for (const QString& one : live)
            if (IpcServer::ask(pipeOf(one), {{"do", "about"}}, reply)) print(STD_OUTPUT_HANDLE, reply["text"].toString() + u'\n');
        return 0;
    }
    // The only one there is, whatever its name.
    if (!picked && !live.contains(id) && live.size() == 1) id = live[0];
    if (what == u"log") return showLog(id, words.contains(QStringLiteral("-f")));

    QJsonObject request;
    if (what == u"kill") request["do"] = "quit";
    else if (what == u"reload") request = {{"do", "reload"}, {"hard", words.contains(QStringLiteral("--hard"))}};
    else if (what == u"ipc" && words.value(1) == u"show") request["do"] = "show";
    else if (what == u"ipc" && ((words.value(1) == u"call" && words.size() >= 4) || (words.value(1) == u"get" && words.size() == 4))) request = {{"do", words[1]}, {"target", words[2]}, {"name", words[3]}, {"arguments", QJsonArray::fromStringList(words.mid(4))}};
    else return fail(QStringLiteral("Not a command: %1\nwinshell help lists them").arg(words.join(u' ')));
    if (!IpcServer::ask(pipeOf(id), request, reply)) return fail(QStringLiteral("No shell is running"));
    const QString text = reply["text"].toString();
    if (!reply["ok"].toBool()) return fail(text);
    if (!text.isEmpty()) print(STD_OUTPUT_HANDLE, text.endsWith(u'\n') ? text : text + u'\n');
    // So that it can be started again right after
    for (int i = 0; what == u"kill" && running().contains(id); i++) {
        if (i == 100) return fail(QStringLiteral("The shell is still running"));
        Sleep(50);
    }
    return 0;
}

static BOOL WINAPI interrupted(DWORD event) {
    QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
    // The process ends once this returns.
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) Sleep(3000);
    return true;
}

int main(int argc, char** argv) {
    if (argc == 4 && qstrcmp(argv[1], "--guard") == 0) return Explorer::guard(DWORD(atoi(argv[2])), atoi(argv[3]));

    QCoreApplication::setApplicationName(QStringLiteral("winshell"));
    QCoreApplication::setApplicationVersion(QStringLiteral(WINSHELL_VERSION));
    QStringList words, options;
    QString file = configs() + QStringLiteral("/shell.qml");
    bool picked = false, watch = true, detach = false;
    {
        // From Windows, argv has lost what the code page of the PC can't write.
        int count = 0;
        LPWSTR* list = CommandLineToArgvW(GetCommandLineW(), &count);
        QStringList given;
        for (int i = 1; i < count; i++) given.append(QString::fromWCharArray(list[i]));
        LocalFree(list);
        while (!given.isEmpty()) {
            const QString word = given.takeFirst();
            if (!word.startsWith(u'-')) {
                words = QStringList(word) + given;
                break;
            }
            if (word == u"-c" || word == u"--config" || word == u"-p" || word == u"--path") {
                if (given.isEmpty()) return fail(word + QStringLiteral(" needs a value"));
                const QString value = given.takeFirst();
                file = word.contains(u'c') ? configs() + u'/' + value + QStringLiteral("/shell.qml") : QFileInfo(value).isDir() ? value + QStringLiteral("/shell.qml") : value;
                file = QFileInfo(file).absoluteFilePath();
                options = {QStringLiteral("-p"), QDir::toNativeSeparators(file)};
                picked = true;
            } else if (word == u"-d" || word == u"--daemonize") {
                detach = true;
            } else if (word == u"--no-watch") {
                watch = false;
            } else if (word == u"--version") {
                return print(STD_OUTPUT_HANDLE, QStringLiteral("winshell %1, Qt %2\n").arg(QStringLiteral(WINSHELL_VERSION), QString::fromLatin1(qVersion()))), 0;
            } else if (word == u"-h" || word == u"--help") {
                return print(STD_OUTPUT_HANDLE, HELP.arg(QStringLiteral(WINSHELL_VERSION))), 0;
            } else {
                return fail(QStringLiteral("Not an option: %1\nwinshell help lists them").arg(word));
            }
        }
    }
    const QString id = idOf(file);
    if (!words.isEmpty()) {
        QCoreApplication app(argc, argv);
        return command(words, id, picked, file);
    }

    if (!QFile::exists(file)) return fail(QStringLiteral("There is no %1\nTo start with the default shell: winshell init").arg(QDir::toNativeSeparators(file)));
    if (IpcServer::isTaken(pipeOf(id))) return fail(QStringLiteral("This shell runs already. End it with: winshell kill"));
    if (detach) {
        QCoreApplication app(argc, argv);
        if (!watch) options.append(QStringLiteral("--no-watch"));
        QProcess process;
        process.setProgram(QCoreApplication::applicationDirPath() + QStringLiteral("/winshellw.exe"));
        process.setArguments(options);
        process.setStandardOutputFile(QProcess::nullDevice());
        process.setStandardErrorFile(QProcess::nullDevice());
        return process.startDetached() ? 0 : fail(QStringLiteral("Could not start winshellw.exe"));
    }

    Shell::readPragmas(file);
    QQuickWindow::setDefaultAlphaBuffer(true);
    engine::slim();
    if (!qEnvironmentVariableIsSet("QT_QUICK_CONTROLS_STYLE")) QQuickStyle::setStyle(QStringLiteral("Basic"));
    QGuiApplication app(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    SetConsoleCtrlHandler(interrupted, true);

    shellUrl = QUrl::fromLocalFile(QFileInfo(file).absolutePath()).toString() + u'/';
    logFile.setFileName(logOf(id));
    if (!logFile.open(QIODevice::WriteOnly)) print(STD_ERROR_HANDLE, QStringLiteral("Could not write the log\n"));
    qInstallMessageHandler(write);

    const IpcServer server(pipeOf(id));
    Shell::instance()->start(QFileInfo(file).canonicalFilePath(), id, watch);
    const int code = QGuiApplication::exec();
    // Everything is put back by now. A normal exit lets the media controls of Windows call into a program that is half gone.
    logFile.close();
    TerminateProcess(GetCurrentProcess(), UINT(code));
    return code;
}
