#pragma once
#include "pch.h"

#include <QLocalServer>
#include <QLocalSocket>

// The C library has macros with the names of two properties here.
#undef stdout
#undef stderr

/// Takes what a program or a socket writes.
class DataStreamParser : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Use SplitParser or StdioCollector")
public:
    using QObject::QObject;
    virtual void feed(const QByteArray& data) = 0;
    virtual void end() = 0;

Q_SIGNALS:
    void read(const QString& data);
};

/// `read` for each line, or each part that ends with `splitMarker`. An empty marker passes everything on as it comes.
class SplitParser : public DataStreamParser {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString splitMarker MEMBER m_marker NOTIFY splitMarkerChanged)
public:
    using DataStreamParser::DataStreamParser;
    void feed(const QByteArray& data) override;
    void end() override;

Q_SIGNALS:
    void splitMarkerChanged();

private:
    QString m_marker = QStringLiteral("\n");
    QByteArray m_rest;
};

/// Everything a program wrote, in one piece.
class StdioCollector : public DataStreamParser {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text READ text NOTIFY dataChanged)
    Q_PROPERTY(QByteArray data READ data NOTIFY dataChanged)
    /// false fills `text` while the program still runs.
    Q_PROPERTY(bool waitForEnd MEMBER m_wait NOTIFY waitForEndChanged)
public:
    using DataStreamParser::DataStreamParser;
    QString text() const { return QString::fromUtf8(m_data); }
    QByteArray data() const { return m_data; }
    void feed(const QByteArray& data) override;
    void end() override;

Q_SIGNALS:
    void dataChanged();
    void waitForEndChanged();
    void streamFinished();

private:
    QByteArray m_data, m_buffer;
    bool m_wait = true;
};

/// A program that ends with the shell.
class Process : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_PROPERTY(QStringList command MEMBER m_command NOTIFY commandChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(QVariant processId READ processId NOTIFY runningChanged)
    Q_PROPERTY(QString workingDirectory MEMBER m_folder NOTIFY workingDirectoryChanged)
    /// Added to the environment. null removes a variable.
    Q_PROPERTY(QVariantMap environment MEMBER m_environment NOTIFY environmentChanged)
    Q_PROPERTY(bool clearEnvironment MEMBER m_clear NOTIFY environmentChanged)
    Q_PROPERTY(DataStreamParser* stdout READ out WRITE setOut NOTIFY stdoutChanged)
    Q_PROPERTY(DataStreamParser* stderr READ err WRITE setErr NOTIFY stderrChanged)
    Q_PROPERTY(bool stdinEnabled READ stdinEnabled WRITE setStdinEnabled NOTIFY stdinEnabledChanged)

public:
    using QObject::QObject;
    ~Process() override;
    bool running() const { return m_complete ? m_process != nullptr : m_wanted; }
    void setRunning(bool running);
    QVariant processId() const { return m_process ? QVariant(m_process->processId()) : QVariant::fromValue(nullptr); }
    DataStreamParser* out() const { return m_out; }
    void setOut(DataStreamParser* parser);
    DataStreamParser* err() const { return m_err; }
    void setErr(DataStreamParser* parser);
    bool stdinEnabled() const { return m_stdin; }
    void setStdinEnabled(bool on);
    void classBegin() override {}
    void componentComplete() override;

    /// Stops what runs and starts this.
    Q_INVOKABLE void exec(const QVariant& command);
    Q_INVOKABLE void write(const QString& data);
    Q_INVOKABLE void startDetached();
    /// Windows has no signals, any of them ends the program.
    Q_INVOKABLE void signal(int) { setRunning(false); }

Q_SIGNALS:
    void started();
    void exited(int exitCode, int exitStatus);
    void commandChanged();
    void runningChanged();
    void workingDirectoryChanged();
    void environmentChanged();
    void stdoutChanged();
    void stderrChanged();
    void stdinEnabledChanged();

private:
    void start();
    void setup(QProcess& process) const;
    QStringList m_command;
    QString m_folder;
    QVariantMap m_environment;
    QPointer<DataStreamParser> m_out, m_err;
    QProcess* m_process = nullptr;
    bool m_clear = false, m_stdin = false, m_wanted = false, m_complete = false;
};

/// A named pipe.
class Socket : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(bool connected READ isConnected WRITE setConnected NOTIFY connectedChanged)
    Q_PROPERTY(DataStreamParser* parser MEMBER m_parser NOTIFY parserChanged)

public:
    explicit Socket(QObject* parent = nullptr);
    void adopt(QLocalSocket* socket);
    QString path() const { return m_path; }
    void setPath(const QString& path);
    bool isConnected() const { return m_socket && m_socket->state() == QLocalSocket::ConnectedState; }
    void setConnected(bool connected);
    Q_INVOKABLE void write(const QString& data);
    Q_INVOKABLE void flush();

Q_SIGNALS:
    void pathChanged();
    void connectedChanged();
    void parserChanged();
    void error(int error);

private:
    QLocalSocket* m_socket = nullptr;
    QPointer<DataStreamParser> m_parser;
    QString m_path;
};

/// Listens on a named pipe and makes a `handler` for each connection.
class SocketServer : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_CLASSINFO("DefaultProperty", "handler")
    Q_PROPERTY(QString path MEMBER m_path NOTIFY pathChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QQmlComponent* handler MEMBER m_handler NOTIFY handlerChanged)

public:
    explicit SocketServer(QObject* parent = nullptr);
    bool active() const { return m_active; }
    void setActive(bool active);
    void classBegin() override {}
    void componentComplete() override;

Q_SIGNALS:
    void pathChanged();
    void activeChanged();
    void handlerChanged();

private:
    void update();
    QLocalServer m_server;
    QString m_path;
    QQmlComponent* m_handler = nullptr;
    bool m_active = false, m_complete = false;
};
