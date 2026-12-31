#include "shell.h"

#include <mmsystem.h>
#define SECURITY_WIN32
#include <security.h>
#include <shellapi.h>
#include <taskschd.h>
#include <wrl/client.h>

#include "apps.h"
#include "compat.h"
#include "engine.h"
#include "file.h"
#include "icons.h"
#include "ipc.h"
#include "keys.h"
#include "panel.h"
#include "tray.h"

using Microsoft::WRL::ComPtr;

// Loads components that ask for it in the background, a few milliseconds at a time.
class Incubation : public QObject, public QQmlIncubationController {
public:
    explicit Incubation(QObject* parent) : QObject(parent) {}

protected:
    void incubatingObjectCountChanged(int count) override {
        if (count && !m_timer) m_timer = startTimer(starting() ? 0 : 8);
        if (!count && m_timer) killTimer(std::exchange(m_timer, 0));
    }
    void timerEvent(QTimerEvent*) override { incubateFor(starting() ? 30 : 4); }

private:
    // Nothing moves yet that could stutter.
    bool starting() const { return m_since.elapsed() < 10000; }
    QElapsedTimer m_since = [] { QElapsedTimer t; t.start(); return t; }();
    int m_timer = 0;
};

// Folders

Folders::Folders(const QString& shell) : m_shell(shell), m_written(storage()) {}

// The virus scanner takes 5 ms for every text file that is opened for the first time after Windows started. It does
// many at once though.
void Folders::readAhead() {
    std::thread([] {
        QStringList files;
        for (const QString& folder : {storage(), QFileInfo(processPath(GetCurrentProcessId())).path() + QStringLiteral("/qml")})
            for (QDirIterator it(folder, {QStringLiteral("qmldir")}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) files.append(it.next());
        const auto next = std::make_shared<std::atomic<qsizetype>>(0);
        for (int i = 0; i < 8; i++)
            std::thread([files, next] {
                for (qsizetype at; (at = (*next)++) < files.size();)
                    if (QFile file(files[at]); file.open(QIODevice::ReadOnly)) file.readAll();
            }).detach();
    }).detach();
}

QUrl Folders::intercept(const QUrl& url, DataType type) {
    // A path of Windows looks like a url whose scheme is the drive. With this it works for pictures too.
    if (type == UrlString && url.scheme().size() == 1) return QUrl::fromLocalFile(QUrl::fromPercentEncoding(url.toEncoded()));
    if (type != QmldirFile || !url.isLocalFile()) return url;
    const QString path = url.toLocalFile();
    const QMutexLocker lock(&m_guard);
    if (const auto known = m_known.constFind(path); known != m_known.cend()) return *known;
    QUrl& answer = m_known[path] = url;
    if (QFile::exists(path)) return answer;
    QByteArray lines;
    QDir folder = QFileInfo(path).dir();
    const QString module = QDir(modules()).relativeFilePath(folder.path());
    const bool own = module == u"qs" || module.startsWith(u"qs/");
    if (own) {
        folder.setPath(m_shell + module.mid(2));
        if (!folder.exists()) return answer;
        lines = "module " + QString(module).replace(u'/', u'.').toUtf8() + "\nprefer " + folder.path().toUtf8() + "/\n";
    }
    const QFileInfoList files = folder.entryInfoList({QStringLiteral("*.qml")}, QDir::Files);
    if (files.isEmpty() && !own) return answer;
    // The answer is kept for as long as the folder looks the same from outside, so that the files stay closed.
    QCryptographicHash state(QCryptographicHash::Sha1);
    for (const QFileInfo& info : files) state.addData(QStringLiteral("%1 %2 %3\n").arg(info.fileName()).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch()).toUtf8());
    const QByteArray first = "# 1 " + state.result().toHex() + '\n';
    const QString place = m_written + u'/' + QString::fromLatin1(QCryptographicHash::hash((own ? "qs " : "") + folder.path().toUtf8(), QCryptographicHash::Sha1).toHex()) + QStringLiteral("/qmldir");
    if (QFile kept(place); kept.open(QIODevice::ReadOnly) && kept.readLine() == first) {
        if (!kept.atEnd()) answer = QUrl::fromLocalFile(place);
        return answer;
    }
    for (const QFileInfo& info : files) {
        QFile file(info.filePath());
        static const QRegularExpression pragma(QStringLiteral(R"(^\s*pragma\s+Singleton\b)"), QRegularExpression::MultilineOption);
        if (info.baseName().isEmpty() || !info.baseName()[0].isUpper() || !file.open(QIODevice::ReadOnly)) continue;
        const bool single = pragma.match(QString::fromUtf8(file.read(4096))).hasMatch();
        if (single || own) lines += (single ? "singleton " : "") + info.completeBaseName().toUtf8() + " 1.0 " + info.fileName().toUtf8() + '\n';
    }
    QDir().mkpath(QFileInfo(place).path());
    QSaveFile file(place);
    if (file.open(QIODevice::WriteOnly) && file.write(first + lines) >= 0 && file.commit() && !lines.isEmpty()) answer = QUrl::fromLocalFile(place);
    return answer;
}

// Generation

Generation::Generation(const QString& file) : m_file(file), m_folders(QFileInfo(file).absolutePath()), m_engine(std::make_unique<QQmlEngine>()) {
    m_engine->addUrlInterceptor(&m_folders);
    m_engine->addImportPath(m_folders.modules());
    m_engine->setIncubationController(new Incubation(m_engine.get()));
    m_engine->addImageProvider(QStringLiteral("icon"), new IconProvider);
    m_engine->addImageProvider(QStringLiteral("tray"), new TrayImageProvider);
    connect(m_engine.get(), &QQmlEngine::quit, qApp, &QCoreApplication::quit, Qt::QueuedConnection);
}

Generation::~Generation() {
    m_root.reset();
    m_engine.reset();
}

bool Generation::load() {
    QQmlComponent component(m_engine.get(), QUrl::fromLocalFile(m_file), QQmlComponent::PreferSynchronous);
    if (component.isReady()) m_root.reset(component.create());
    if (m_root) return true;
    QStringList lines;
    for (const QQmlError& error : component.errors()) {
        const QString path = error.url().isLocalFile() ? QDir(QFileInfo(m_file).absolutePath()).relativeFilePath(error.url().toLocalFile()) : error.url().toString();
        lines.append(QStringLiteral("%1:%2:%3  %4").arg(path).arg(error.line()).arg(error.column()).arg(error.description()));
    }
    m_errors = lines.isEmpty() ? QStringLiteral("%1 made nothing").arg(m_file) : lines.join(u'\n');
    return false;
}

void Generation::retire() {
    m_engine->setProperty("retired", true);
    PanelLayout::instance()->schedule();
}

bool Generation::isRetired(const QObject* object) {
    const QQmlEngine* engine = qmlEngine(object);
    return engine && engine->property("retired").toBool();
}

// FolderWatch

FolderWatch::FolderWatch(const QString& folder, QObject* parent) : QThread(parent), m_folder(folder), m_stop(CreateEventW(nullptr, true, false, nullptr)) {
    start();
}

FolderWatch::~FolderWatch() {
    SetEvent(m_stop);
    wait();
    CloseHandle(m_stop);
}

void FolderWatch::run() {
    HANDLE folder = CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(m_folder).utf16()), FILE_LIST_DIRECTORY,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (folder == INVALID_HANDLE_VALUE) return;
    OVERLAPPED wait{.hEvent = CreateEventW(nullptr, false, false, nullptr)};
    alignas(DWORD) char buffer[16384];
    for (;;) {
        DWORD size = 0;
        if (!ReadDirectoryChangesW(folder, buffer, sizeof buffer, true, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE, nullptr, &wait, nullptr)) break;
        HANDLE events[] = {m_stop, wait.hEvent};
        if (WaitForMultipleObjects(2, events, false, INFINITE) != WAIT_OBJECT_0 + 1) {
            CancelIo(folder);
            GetOverlappedResult(folder, &wait, &size, true);
            break;
        }
        if (!GetOverlappedResult(folder, &wait, &size, false)) break;
        for (const char* at = buffer; size;) {
            const auto* note = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(at);
            Q_EMIT changed(QString::fromWCharArray(note->FileName, note->FileNameLength / sizeof(wchar_t)));
            if (!note->NextEntryOffset) break;
            at += note->NextEntryOffset;
        }
        // Too many at once to list.
        if (!size) Q_EMIT changed(QStringLiteral("*.qml"));
    }
    CloseHandle(wait.hEvent);
    CloseHandle(folder);
}

// Shell

void Shell::readPragmas(const QString& shell) {
    QFile file(shell);
    if (!file.open(QIODevice::ReadOnly)) return;
    static const QRegularExpression env(QStringLiteral(R"(^//@\s*pragma\s+Env\s+(\w+)\s*=\s*(.*)$)"));
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith(u"import")) return;
        if (const auto m = env.match(line); m.hasMatch() && !qEnvironmentVariableIsSet(m.captured(1).toUtf8())) qputenv(m.captured(1).toUtf8(), m.captured(2).toUtf8());
    }
}

Shell* Shell::instance() {
    static auto* one = new Shell;
    return one;
}

void Shell::start(const QString& file, const QString& id, bool watch) {
    m_file = QFile::exists(file) ? QFileInfo(file).canonicalFilePath() : file;
    m_id = id;
    registerQuickshell();
    // Right after signing in everything starts at once.
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
    QTimer::singleShot(10000, this, [] { SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS); });
    // Lists the programs in the background meanwhile.
    DesktopEntries::instance();
    m_later.setSingleShot(true);
    m_later.setInterval(120);
    connect(&m_later, &QTimer::timeout, this, [this] { reload(false); });
    // Everything goes before the event loop does, while windows can still be closed properly.
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        m_watch.reset();
        m_current.reset();
        delete m_notice;
        m_welcome.reset();
        m_noticeEngine.reset();
    });
    if (QFile::exists(m_file)) {
        setWatching(watch);
        reload(false);
        return;
    }
    qInfo().noquote() << "There is no" << QDir::toNativeSeparators(m_file);
    m_noticeEngine = std::make_unique<QQmlEngine>();
    QQmlComponent component(m_noticeEngine.get(), QUrl(QStringLiteral("qrc:/winshell/Welcome.qml")));
    m_welcome.reset(component.create());
    if (!m_welcome) qWarning() << component.errorString();
    // shortcut: `pragma Env` in it counts from the next start on, that needs a new process.
    auto* wait = new QTimer(this);
    connect(wait, &QTimer::timeout, this, [this, wait, watch] {
        if (!QFile::exists(m_file)) return;
        wait->deleteLater();
        m_welcome.reset();
        setWatching(watch);
        reload(false);
    });
    wait->start(500);
}

void Shell::setWatching(bool watching) {
    if (watching == isWatching()) return;
    m_watch.reset();
    if (!watching) return;
    m_watch = std::make_unique<FolderWatch>(folder());
    connect(m_watch.get(), &FolderWatch::changed, this, [this](const QString& file) {
        static const QRegularExpression code(QStringLiteral(R"((\.(qml|js|mjs)|(^|[\\/])qmldir|(^|[\\/])(icons|fonts)[\\/].+)$)"));
        if (code.match(file).hasMatch()) m_later.start();
    });
}

/// What is in the `fonts` folder can be used by name without being installed. Symbols another font lacks are
/// taken from them too, in the order of their files.
void Shell::loadFonts() {
    for (QDirIterator it(folder() + QStringLiteral("/fonts"), {"*.ttf", "*.otf", "*.ttc"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
        const QString file = it.next();
        if (m_fonts.contains(file)) continue;
        m_fonts.insert(file);
        const int id = engine::addFont(file);
        if (id < 0) qWarning().noquote() << "Not a font:" << QDir::toNativeSeparators(file);
        else qInfo().noquote() << "Font" << QFontDatabase::applicationFontFamilies(id).join(QStringLiteral(", "));
        if (id >= 0) m_symbols.append(QFontDatabase::applicationFontFamilies(id).first());
    }
    QFontDatabase::setApplicationFallbackFontFamilies(QChar::Script_Common, m_symbols);
}

void Shell::reload(bool hard) {
    const bool first = !m_current;
    m_hard = hard;
    m_quiet = false;
    pictures::forget();
    loadFonts();
    auto next = std::make_unique<Generation>(m_file);
    const bool ok = next->load();
    m_hard = false;
    // The name Quickshell has for it, end-4's shell shows a notice of its own.
    if (!first && qEnvironmentVariableIntValue("QS_NO_RELOAD_POPUP")) m_quiet = true;
    if (!ok) {
        qCritical().noquote() << "Could not load the shell\n" + next->errors();
        Q_EMIT reloadFailed(next->errors());
        if (!m_quiet) notice(first ? QStringLiteral("Could not load the shell") : QStringLiteral("Could not reload, the old one keeps running"), next->errors(), true);
        return;
    }
    std::shared_ptr<Generation> old = std::move(m_current);
    m_current = std::move(next);
    if (old) {
        old->retire();
        // Until the new windows have drawn.
        QTimer::singleShot(150, this, [old]() mutable { old.reset(); });
    }
    qInfo().noquote() << (first ? "Loaded" : "Reloaded") << QDir::toNativeSeparators(m_file);
    if (!first) Q_EMIT reloadCompleted();
    if (m_quiet || first) delete m_notice;
    else notice(QStringLiteral("Reloaded"), {}, false);
}

void Shell::notice(const QString& title, const QString& text, bool error) {
    if (!m_noticeEngine) m_noticeEngine = std::make_unique<QQmlEngine>();
    delete m_notice;
    QQmlComponent component(m_noticeEngine.get(), QUrl(QStringLiteral("qrc:/winshell/Notice.qml")));
    m_notice = component.createWithInitialProperties({{"heading", title}, {"message", text}, {"error", error}});
    if (!m_notice) qWarning() << component.errorString();
}

// Global

Global::Global() {
    connect(Screens::instance(), &Screens::changed, this, &Global::screensChanged);
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &Global::clipboardTextChanged);
    connect(Shell::instance(), &Shell::reloadCompleted, this, &Global::reloadCompleted);
    connect(Shell::instance(), &Shell::reloadFailed, this, &Global::reloadFailed);
}

QString Global::folder(const char* kind) const {
    const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/winshell/%1/%2").arg(QLatin1StringView(kind), Shell::instance()->id());
    QDir().mkpath(path);
    return path;
}

void Global::setWorkingDirectory(const QString& path) {
    if (QDir::setCurrent(path)) Q_EMIT workingDirectoryChanged();
}

void Global::setWatchFiles(bool on) {
    if (on == watchFiles()) return;
    Shell::instance()->setWatching(on);
    Q_EMIT watchFilesChanged();
}

// A task starts with the sign-in, even before Explorer. Explorer goes through the Run key one program after the other
// and only once it's done itself, so that is for when Windows takes no task.
static const QString RUN = QStringLiteral("HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");
static const QString TASK = QStringLiteral(R"(<?xml version="1.0" encoding="UTF-16"?>
<Task version="1.2" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task">
  <Triggers><LogonTrigger><UserId>%1</UserId></LogonTrigger></Triggers>
  <Principals><Principal id="user"><UserId>%1</UserId><LogonType>InteractiveToken</LogonType></Principal></Principals>
  <Settings>
    <MultipleInstancesPolicy>Parallel</MultipleInstancesPolicy>
    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>
    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>
    <ExecutionTimeLimit>PT0S</ExecutionTimeLimit>
    <Priority>4</Priority>
  </Settings>
  <Actions Context="user"><Exec><Command>%2</Command><Arguments>%3</Arguments><WorkingDirectory>%4</WorkingDirectory></Exec></Actions>
</Task>)");

struct Text {
    BSTR is;
    Text(const QString& from) : is(SysAllocStringLen(reinterpret_cast<const OLECHAR*>(from.utf16()), UINT(from.size()))) {}
    ~Text() { SysFreeString(is); }
};

static QString userName() {
    wchar_t name[512];
    ULONG size = 512;
    return GetUserNameExW(NameSamCompatible, name, &size) ? QString::fromWCharArray(name, size) : QString();
}

/// All users of the PC share the list of tasks.
static QString taskName() {
    return QStringLiteral("winshell ") + userName().section(u'\\', -1) + (QStandardPaths::isTestModeEnabled() ? QStringLiteral(" test") : QString());
}

static ComPtr<ITaskFolder> tasks() {
    needCom();
    ComPtr<ITaskService> service;
    ComPtr<ITaskFolder> folder;
    if (SUCCEEDED(CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&service))) && SUCCEEDED(service->Connect({}, {}, {}, {}))) service->GetFolder(Text(QStringLiteral("\\")).is, &folder);
    return folder;
}

QString Global::autostartCommand() {
    const auto folder = tasks();
    ComPtr<IRegisteredTask> task;
    VARIANT_BOOL on = VARIANT_FALSE;
    BSTR about = nullptr;
    if (folder && SUCCEEDED(folder->GetTask(Text(taskName()).is, &task)) && SUCCEEDED(task->get_Enabled(&on)) && on && SUCCEEDED(task->get_Xml(&about))) {
        QXmlStreamReader xml(QString::fromWCharArray(about));
        SysFreeString(about);
        QString program, arguments;
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement) continue;
            if (xml.name() == u"Command") program = xml.readElementText();
            else if (xml.name() == u"Arguments") arguments = xml.readElementText();
        }
        return u'"' + program + QStringLiteral("\" ") + arguments;
    }
    return registry::read(RUN, QStringLiteral("winshell")).toString();
}

bool Global::setAutostartFile(const QString& file) {
    const auto folder = tasks();
    if (!file.isEmpty()) {
        const QString program = QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + QStringLiteral("/winshellw.exe"));
        const QString arguments = QStringLiteral("-p \"%1\"").arg(QDir::toNativeSeparators(file));
        const QString task = TASK.arg(userName().toHtmlEscaped(), program.toHtmlEscaped(), arguments.toHtmlEscaped(), QDir::toNativeSeparators(QDir::homePath()).toHtmlEscaped());
        ComPtr<IRegisteredTask> made;
        const HRESULT result = folder ? folder->RegisterTask(Text(taskName()).is, Text(task).is, TASK_CREATE_OR_UPDATE, {}, {}, TASK_LOGON_INTERACTIVE_TOKEN, {}, &made) : E_FAIL;
        if (FAILED(result)) return !registry::write(RUN, QStringLiteral("winshell"), QStringLiteral("\"%1\" %2").arg(program, arguments));
    } else if (folder) {
        const HRESULT result = folder->DeleteTask(Text(taskName()).is, 0);
        if (FAILED(result) && result != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) return false;
    }
    const LSTATUS result = RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN.section(u'\\', 1).toStdWString().c_str(), L"winshell");
    return !result || result == ERROR_FILE_NOT_FOUND;
}

void Global::setAutostart(bool on) {
    if (!setAutostartFile(on ? Shell::instance()->file() : QString())) qWarning() << "Windows did not change what starts with it";
    Q_EMIT autostartChanged();
}

void Global::reload(bool hard) {
    // The engine that asks can't be replaced while it runs.
    queue(Shell::instance(), [hard] { Shell::instance()->reload(hard); });
}

QVariant Global::env(const QString& name) const {
    const QByteArray key = name.toLocal8Bit();
    return qEnvironmentVariableIsSet(key) ? QVariant(qEnvironmentVariable(key)) : QVariant::fromValue(nullptr);
}

void Global::execDetached(const QVariant& command) const {
    QVariant given = command;
    if (given.metaType() == QMetaType::fromType<QJSValue>()) given = given.value<QJSValue>().toVariant();
    const QVariantMap context = given.toMap();
    QStringList words = context.isEmpty() ? given.toStringList() : context.value(QStringLiteral("command")).toStringList();
    if (words.isEmpty()) return void(qWarning() << "execDetached needs a list of program and arguments");
    QProcess process;
    process.setProgram(words.takeFirst());
    process.setArguments(words);
    process.setWorkingDirectory(context.value(QStringLiteral("workingDirectory")).toString());
    if (const QVariantMap more = context.value(QStringLiteral("environment")).toMap(); !more.isEmpty()) {
        auto environment = QProcessEnvironment::systemEnvironment();
        for (auto it = more.begin(); it != more.end(); ++it) environment.insert(it.key(), it->toString());
        process.setProcessEnvironment(environment);
    }
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a) { a->flags |= CREATE_NO_WINDOW; });
    if (!process.startDetached()) qWarning().noquote() << "Could not start" << process.program() + u':' << process.errorString();
}

void Global::open(const QString& target, const QString& arguments, bool admin) const {
    const std::wstring file = target.toStdWString(), args = arguments.toStdWString();
    SHELLEXECUTEINFOW info{.cbSize = sizeof info, .fMask = SEE_MASK_ASYNCOK | SEE_MASK_FLAG_NO_UI, .lpVerb = admin ? L"runas" : nullptr, .lpFile = file.c_str(), .lpParameters = args.empty() ? nullptr : args.c_str(), .nShow = SW_SHOWNORMAL};
    AllowSetForegroundWindow(ASFW_ANY);
    if (!ShellExecuteExW(&info)) qWarning().noquote() << "Could not open" << target + u':' << errorText(HRESULT_FROM_WIN32(GetLastError()));
}

void Global::sendKeys(const QString& keys) const {
    if (!pressKeys(keys)) qWarning().noquote() << "Not a key combination:" << keys;
}

QString Global::iconPath(const QString& name, const QVariant& fallback) const {
    const QString other = fallback.metaType() == QMetaType::fromType<QString>() ? fallback.toString() : QString();
    if (name.isEmpty()) return iconUrl(other);
    if (const QString own = pictures::find({name}, name); !own.isEmpty()) return iconUrl(own);
    // Not a path, so the name of an app.
    const DesktopEntry* entry = name.contains(u'\\') || name.contains(u'/') ? nullptr : DesktopEntries::instance()->heuristicLookup(name);
    if (entry) return iconUrl(entry->id, {entry->name, entry->path});
    // `true` asks whether there is one.
    if (fallback.metaType() == QMetaType::fromType<bool>() && fallback.toBool() && !QFileInfo::exists(name)) return {};
    return iconUrl(name);
}

ShellScreen* Global::screenAt(qreal x, qreal y) const {
    return Screens::instance()->find(QGuiApplication::screenAt(QPoint(int(x), int(y))));
}

void Global::start(const QString& file) const {
    execDetached(QStringList{QCoreApplication::applicationDirPath() + QStringLiteral("/winshellw.exe"), QStringLiteral("-p"), file});
}

void Global::playSound(const QString& file) const {
    PlaySoundW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(file).utf16()), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

QString Global::call(const QString& target, const QString& function, const QStringList& arguments) const {
    IpcHandler* handler = IpcHandler::find(target);
    bool ok = false;
    const QString text = handler ? handler->call(function, arguments, ok) : QStringLiteral("There is no IpcHandler with the target %1").arg(target);
    if (!ok) qWarning().noquote() << text;
    return text;
}
