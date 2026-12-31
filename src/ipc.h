#pragma once
#include "pch.h"

#include <QLocalServer>

/// Functions of the shell that `winshell ipc call <target> <function>` runs.
class IpcHandler : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_PROPERTY(QString target MEMBER m_target NOTIFY targetChanged)
    Q_PROPERTY(bool enabled MEMBER m_enabled NOTIFY enabledChanged)

public:
    explicit IpcHandler(QObject* parent = nullptr);
    ~IpcHandler() override;
    void classBegin() override {}
    void componentComplete() override;
    static IpcHandler* find(const QString& target);
    static QString describe();
    /// Sets `ok` to false and returns why.
    QString call(const QString& function, const QStringList& arguments, bool& ok);
    QString get(const QString& property, bool& ok) const;

Q_SIGNALS:
    void targetChanged();
    void enabledChanged();

private:
    static QList<IpcHandler*> s_all;
    QString m_target;
    bool m_enabled = true;
};

/// Answers the command line.
class IpcServer : public QObject {
    Q_OBJECT
public:
    explicit IpcServer(const QString& name, QObject* parent = nullptr);
    /// Another one with this name runs already.
    static bool isTaken(const QString& name);
    /// Asks a running shell. Returns false when there's none.
    static bool ask(const QString& name, const QJsonObject& request, QJsonObject& reply);

private:
    QJsonObject answer(const QJsonObject& request);
    QLocalServer m_server;
};
