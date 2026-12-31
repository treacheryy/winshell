#pragma once
#include "native.h"
#include "screens.h"

/// Lets files with `pragma Singleton` work without a qmldir next to them.
class Folders : public QQmlAbstractUrlInterceptor {
public:
    explicit Folders(const QString& shell);
    /// Opens what the engine will ask for first. Before anything else, it goes on in the background.
    static void readAhead();
    QUrl intercept(const QUrl& url, DataType type) override;
    /// Where the engine looks for `import qs.some.folder`, which is a folder of the shell.
    QString modules() const { return m_written + QStringLiteral("/modules"); }

private:
    static QString storage() { return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/folders"); }
    QString m_shell, m_written;
    QMutex m_guard;
    QHash<QString, QUrl> m_known;
};

/// One loading of shell.qml, with an engine of its own.
class Generation : public QObject {
    Q_OBJECT
public:
    explicit Generation(const QString& file);
    ~Generation() override;
    bool load();
    const QString& errors() const { return m_errors; }
    /// Replaced by a newer one. Its windows give up their place.
    void retire();
    static bool isRetired(const QObject* object);

private:
    QString m_file, m_errors;
    Folders m_folders;
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QObject> m_root;
};

/// Says when a file below a folder changes.
class FolderWatch : public QThread {
    Q_OBJECT
public:
    explicit FolderWatch(const QString& folder, QObject* parent = nullptr);
    ~FolderWatch() override;

Q_SIGNALS:
    void changed(const QString& file);

protected:
    void run() override;

private:
    QString m_folder;
    HANDLE m_stop;
};

/// Loads the shell and loads it again when its files change.
class Shell : public QObject {
    Q_OBJECT
public:
    static Shell* instance();
    /// Sets the environment that lines such as `//@ pragma Env NAME=value` at the top of shell.qml ask for. Before there's a QGuiApplication.
    static void readPragmas(const QString& file);
    /// `id` names its folders for data. Without the file there is a welcome until someone writes it.
    void start(const QString& file, const QString& id, bool watch);
    void reload(bool hard);
    QString file() const { return m_file; }
    QString folder() const { return QFileInfo(m_file).absolutePath(); }
    QString id() const { return m_id; }
    void setWatching(bool watching);
    bool isWatching() const { return m_watch != nullptr; }
    bool isLoadingHard() const { return m_hard; }
    void quietNotice() { m_quiet = true; }

Q_SIGNALS:
    void reloadCompleted();
    void reloadFailed(const QString& errors);

private:
    using QObject::QObject;
    void notice(const QString& title, const QString& text, bool error);
    QString m_file, m_id;
    std::unique_ptr<Generation> m_current;
    std::unique_ptr<FolderWatch> m_watch;
    QTimer m_later;
    std::unique_ptr<QQmlEngine> m_noticeEngine;
    std::unique_ptr<QObject> m_welcome;
    QPointer<QObject> m_notice;
    void loadFonts();
    QSet<QString> m_fonts;
    QStringList m_symbols;
    bool m_hard = false, m_quiet = false;
};

/// The shell itself, its folders, and what fits nowhere else.
class Global : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Winshell)
    QML_SINGLETON
    SHARED_SINGLETON(Global)
    Q_PROPERTY(QList<ShellScreen*> screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(int processId READ processId CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    /// The folder of shell.qml. `shellRoot` and `configDir` are the same.
    Q_PROPERTY(QString shellDir READ shellDir CONSTANT)
    Q_PROPERTY(QString shellRoot READ shellDir CONSTANT)
    Q_PROPERTY(QString configDir READ shellDir CONSTANT)
    /// In %LOCALAPPDATA%\\winshell, one for each shell.
    Q_PROPERTY(QString dataDir READ dataDir CONSTANT)
    Q_PROPERTY(QString stateDir READ stateDir CONSTANT)
    Q_PROPERTY(QString cacheDir READ cacheDir CONSTANT)
    Q_PROPERTY(QString workingDirectory READ workingDirectory WRITE setWorkingDirectory NOTIFY workingDirectoryChanged)
    /// Loads the shell again when one of its files changes.
    Q_PROPERTY(bool watchFiles READ watchFiles WRITE setWatchFiles NOTIFY watchFilesChanged)
    /// Starts this shell with Windows.
    Q_PROPERTY(bool autostart READ autostart WRITE setAutostart NOTIFY autostartChanged)
    Q_PROPERTY(QString clipboardText READ clipboardText WRITE setClipboardText NOTIFY clipboardTextChanged)

public:
    QList<ShellScreen*> screens() const { return Screens::instance()->all(); }
    int processId() const { return int(QCoreApplication::applicationPid()); }
    QString version() const { return QStringLiteral(WINSHELL_VERSION); }
    QString shellDir() const { return Shell::instance()->folder(); }
    QString dataDir() const { return folder("data"); }
    QString stateDir() const { return folder("state"); }
    QString cacheDir() const { return folder("cache"); }
    QString workingDirectory() const { return QDir::currentPath(); }
    void setWorkingDirectory(const QString& path);
    bool watchFiles() const { return Shell::instance()->isWatching(); }
    void setWatchFiles(bool on);
    bool autostart() const { return !autostartCommand().isEmpty(); }
    void setAutostart(bool on);
    /// Of any shell. Empty when there's none.
    static QString autostartCommand();
    /// An empty command takes it away.
    static bool setAutostartFile(const QString& file);
    QString clipboardText() const { return QGuiApplication::clipboard()->text(); }
    void setClipboardText(const QString& text) { QGuiApplication::clipboard()->setText(text); }

    /// `hard` also forgets what PersistentProperties kept.
    Q_INVOKABLE void reload(bool hard = false);
    // What calls it goes with the shell, so it has to be done first.
    Q_INVOKABLE void quit() { QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection); }
    Q_INVOKABLE QVariant env(const QString& name) const;
    /// A list of program and arguments, or `{ command, workingDirectory, environment }`. It outlives the shell.
    Q_INVOKABLE void execDetached(const QVariant& command) const;
    /// Opens a file, folder, program or link the way Explorer does.
    Q_INVOKABLE void open(const QString& target, const QString& arguments = {}, bool admin = false) const;
    /// Starts another file as a shell of its own, such as a settings window.
    Q_INVOKABLE void start(const QString& file) const;
    /// Calls a function of an IpcHandler in this shell, as `winshell ipc call` does.
    Q_INVOKABLE QString call(const QString& target, const QString& function, const QStringList& arguments = {}) const;
    /// A .wav file.
    Q_INVOKABLE void playSound(const QString& file) const;
    /// Presses keys in the window in front, such as "Ctrl+C" or "Super+Tab".
    Q_INVOKABLE void sendKeys(const QString& keys) const;
    /// Address of the icon of a file, a program, or an app id, for Image.
    Q_INVOKABLE QString iconPath(const QString& name, const QVariant& fallback = {}) const;
    Q_INVOKABLE QString shellPath(const QString& path) const { return shellDir() + u'/' + path; }
    Q_INVOKABLE QString configPath(const QString& path) const { return shellPath(path); }
    Q_INVOKABLE QString dataPath(const QString& path) const { return dataDir() + u'/' + path; }
    Q_INVOKABLE QString statePath(const QString& path) const { return stateDir() + u'/' + path; }
    Q_INVOKABLE QString cachePath(const QString& path) const { return cacheDir() + u'/' + path; }
    Q_INVOKABLE ShellScreen* screenAt(qreal x, qreal y) const;
    Q_INVOKABLE QPointF cursorPosition() const { return QCursor::pos(); }
    /// Keeps the notice after a reload away. Call it in `onReloadCompleted`.
    Q_INVOKABLE void inhibitReloadPopup() { Shell::instance()->quietNotice(); }

Q_SIGNALS:
    void screensChanged();
    void clipboardTextChanged();
    void watchFilesChanged();
    void workingDirectoryChanged();
    void autostartChanged();
    void reloadCompleted();
    void reloadFailed(const QString& errorString);

private:
    QString folder(const char* kind) const;
};
