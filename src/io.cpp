#include "io.h"

// Parsers

void SplitParser::feed(const QByteArray& data) {
    if (m_marker.isEmpty()) return void(Q_EMIT read(QString::fromUtf8(data)));
    m_rest += data;
    const QByteArray marker = m_marker.toUtf8();
    qsizetype from = 0;
    for (qsizetype at; (at = m_rest.indexOf(marker, from)) >= 0; from = at + marker.size()) {
        QByteArray part = m_rest.mid(from, at - from);
        if (marker == "\n" && part.endsWith('\r')) part.chop(1);
        Q_EMIT read(QString::fromUtf8(part));
    }
    m_rest.remove(0, from);
}

void SplitParser::end() {
    if (!m_rest.isEmpty()) Q_EMIT read(QString::fromUtf8(std::exchange(m_rest, {})));
}

void StdioCollector::feed(const QByteArray& data) {
    m_buffer += data;
    if (m_wait) return;
    m_data = m_buffer;
    Q_EMIT dataChanged();
}

void StdioCollector::end() {
    m_data = std::exchange(m_buffer, {});
    Q_EMIT dataChanged();
    Q_EMIT streamFinished();
}

// Process

/// Windows closes it when the shell ends in any way, and everything in it goes too.
static HANDLE job() {
    static const HANDLE one = [] {
        const HANDLE job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
        limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof limit);
        return job;
    }();
    return one;
}

Process::~Process() {
    if (!m_process) return;
    m_process->disconnect(this);
    m_process->kill();
    m_process->waitForFinished(500);
}

void Process::componentComplete() {
    m_complete = true;
    if (m_wanted) start();
}

void Process::setRunning(bool running) {
    m_wanted = running;
    if (!m_complete) return;
    if (running && !m_process) start();
    if (!running && m_process) m_process->kill();
}

void Process::setOut(DataStreamParser* parser) {
    if (parser == m_out) return;
    m_out = parser;
    Q_EMIT stdoutChanged();
}

void Process::setErr(DataStreamParser* parser) {
    if (parser == m_err) return;
    m_err = parser;
    Q_EMIT stderrChanged();
}

void Process::setStdinEnabled(bool on) {
    if (on == m_stdin) return;
    m_stdin = on;
    if (!on && m_process) m_process->closeWriteChannel();
    Q_EMIT stdinEnabledChanged();
}

void Process::setup(QProcess& process) const {
    process.setProgram(m_command.value(0));
    process.setArguments(m_command.mid(1));
    process.setWorkingDirectory(m_folder);
    auto environment = m_clear ? QProcessEnvironment() : QProcessEnvironment::systemEnvironment();
    for (auto it = m_environment.begin(); it != m_environment.end(); ++it) {
        if (it->isNull()) environment.remove(it.key());
        else environment.insert(it.key(), it->toString());
    }
    process.setProcessEnvironment(environment);
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a) { a->flags |= CREATE_NO_WINDOW; });
}

void Process::start() {
    if (m_command.isEmpty()) return void(qmlWarning(this) << "Process has no command");
    m_process = new QProcess(this);
    setup(*m_process);
    QProcess* process = m_process;
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] {
        const QByteArray data = process->readAllStandardOutput();
        if (m_out) m_out->feed(data);
    });
    connect(process, &QProcess::readyReadStandardError, this, [this, process] {
        const QByteArray data = process->readAllStandardError();
        if (m_err) m_err->feed(data);
    });
    connect(process, &QProcess::started, this, [this, process] {
        if (HANDLE handle = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, false, DWORD(process->processId()))) {
            AssignProcessToJobObject(job(), handle);
            CloseHandle(handle);
        }
        if (!m_stdin) process->closeWriteChannel();
        Q_EMIT runningChanged();
        Q_EMIT started();
    });
    const auto ended = [this, process] {
        if (m_process != process) return false;
        m_process = nullptr;
        m_wanted = false;
        process->deleteLater();
        return true;
    };
    connect(process, &QProcess::finished, this, [this, ended](int code, QProcess::ExitStatus status) {
        if (!ended()) return;
        if (m_out) m_out->end();
        if (m_err) m_err->end();
        Q_EMIT runningChanged();
        Q_EMIT exited(code, status);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, ended](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !ended()) return;
        qmlWarning(this) << "Could not start " << process->program() << ": " << process->errorString();
        Q_EMIT runningChanged();
        Q_EMIT exited(-1, QProcess::CrashExit);
    });
    process->start();
}

void Process::exec(const QVariant& command) {
    QVariant given = command;
    if (given.metaType() == QMetaType::fromType<QJSValue>()) given = given.value<QJSValue>().toVariant();
    if (const QVariantMap context = given.toMap(); !context.isEmpty()) {
        m_command = context.value(QStringLiteral("command")).toStringList();
        if (context.contains(QStringLiteral("workingDirectory"))) m_folder = context.value(QStringLiteral("workingDirectory")).toString();
        if (context.contains(QStringLiteral("environment"))) m_environment = context.value(QStringLiteral("environment")).toMap();
    } else {
        m_command = given.toStringList();
    }
    Q_EMIT commandChanged();
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        connect(m_process, &QProcess::finished, m_process, &QObject::deleteLater);
        m_process = nullptr;
        Q_EMIT runningChanged();
    }
    m_wanted = true;
    if (m_complete) start();
}

void Process::write(const QString& data) {
    if (m_process && m_stdin) m_process->write(data.toUtf8());
}

void Process::startDetached() {
    QProcess process;
    setup(process);
    if (!process.startDetached()) qmlWarning(this) << "Could not start " << process.program() << ": " << process.errorString();
}

// Sockets

Socket::Socket(QObject* parent) : QObject(parent) {}

void Socket::adopt(QLocalSocket* socket) {
    m_socket = socket;
    socket->setParent(this);
    connect(socket, &QLocalSocket::connected, this, &Socket::connectedChanged);
    connect(socket, &QLocalSocket::disconnected, this, [this] {
        if (m_parser) m_parser->end();
        Q_EMIT connectedChanged();
    });
    connect(socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError e) { Q_EMIT error(e); });
    connect(socket, &QLocalSocket::readyRead, this, [this] {
        const QByteArray data = m_socket->readAll();
        if (m_parser) m_parser->feed(data);
    });
    // What came before anyone listened.
    if (socket->bytesAvailable()) QMetaObject::invokeMethod(socket, &QLocalSocket::readyRead, Qt::QueuedConnection);
}

void Socket::setPath(const QString& path) {
    if (path == m_path) return;
    m_path = path;
    Q_EMIT pathChanged();
}

void Socket::setConnected(bool connected) {
    if (connected == isConnected()) return;
    if (!connected) return m_socket->disconnectFromServer();
    if (!m_socket) adopt(new QLocalSocket);
    // After the path, whichever of the two comes first.
    QMetaObject::invokeMethod(this, [this] { m_socket->connectToServer(m_path); }, Qt::QueuedConnection);
}

void Socket::write(const QString& data) {
    if (isConnected()) m_socket->write(data.toUtf8());
}

void Socket::flush() {
    if (m_socket) m_socket->flush();
}

SocketServer::SocketServer(QObject* parent) : QObject(parent) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket* connection = m_server.nextPendingConnection()) {
            QObject* object = m_handler ? m_handler->create(qmlContext(this)) : nullptr;
            auto* socket = qobject_cast<Socket*>(object);
            if (!socket) {
                qmlWarning(this) << "The handler of a SocketServer has to be a Socket";
                delete object;
                delete connection;
                continue;
            }
            socket->setParent(this);
            QJSEngine::setObjectOwnership(socket, QJSEngine::CppOwnership);
            socket->adopt(connection);
            Q_EMIT socket->connectedChanged();
            connect(connection, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
}

void SocketServer::componentComplete() {
    m_complete = true;
    update();
}

void SocketServer::setActive(bool active) {
    if (active == m_active) return;
    m_active = active;
    Q_EMIT activeChanged();
    if (m_complete) update();
}

void SocketServer::update() {
    m_server.close();
    if (m_active && !m_server.listen(m_path)) qmlWarning(this) << "Could not listen on " << m_path << ": " << m_server.errorString();
}
