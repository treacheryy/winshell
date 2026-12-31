#include "ipc.h"

#include <QLocalSocket>

#include "shell.h"

QList<IpcHandler*> IpcHandler::s_all;

IpcHandler::IpcHandler(QObject* parent) : QObject(parent) {}

IpcHandler::~IpcHandler() {
    s_all.removeOne(this);
}

void IpcHandler::componentComplete() {
    s_all.append(this);
}

IpcHandler* IpcHandler::find(const QString& target) {
    for (IpcHandler* handler : std::as_const(s_all))
        if (handler->m_enabled && handler->m_target == target && !Generation::isRetired(handler)) return handler;
    return nullptr;
}

static QString typeName(QMetaType type) {
    return type == QMetaType::fromType<QVariant>() ? QStringLiteral("var") : type == QMetaType::fromType<QString>() ? QStringLiteral("string") : type.isValid() ? QString::fromLatin1(type.name()) : QStringLiteral("void");
}

/// Only what the script added, without the signals of its properties.
static QList<QMetaMethod> functionsOf(const IpcHandler* handler) {
    QList<QMetaMethod> list;
    const QMetaObject* type = handler->metaObject();
    for (int i = IpcHandler::staticMetaObject.methodCount(); i < type->methodCount(); i++)
        if (type->method(i).methodType() != QMetaMethod::Signal) list.append(type->method(i));
    return list;
}

QString IpcHandler::describe() {
    QString text;
    for (const IpcHandler* handler : std::as_const(s_all)) {
        if (!handler->m_enabled || Generation::isRetired(handler)) continue;
        text += QStringLiteral("target %1\n").arg(handler->m_target);
        for (const QMetaMethod& method : functionsOf(handler)) {
            QStringList parameters;
            for (int i = 0; i < method.parameterCount(); i++) parameters.append(QString::fromUtf8(method.parameterNames().value(i)) + QStringLiteral(": ") + typeName(method.parameterMetaType(i)));
            text += QStringLiteral("  function %1(%2): %3\n").arg(QString::fromUtf8(method.name()), parameters.join(QStringLiteral(", ")), typeName(method.returnMetaType()));
        }
        const QMetaObject* type = handler->metaObject();
        for (int i = IpcHandler::staticMetaObject.propertyCount(); i < type->propertyCount(); i++) text += QStringLiteral("  property %1: %2\n").arg(QString::fromLatin1(type->property(i).name()), typeName(type->property(i).metaType()));
    }
    return text;
}

static QString toText(const QVariant& given) {
    QVariant value = given;
    if (!value.isValid()) return {};
    if (value.metaType() == QMetaType::fromType<QJSValue>()) value = value.value<QJSValue>().toVariant();
    if (value.canConvert<QString>() && value.metaType() != QMetaType::fromType<QStringList>()) return value.toString();
    const QJsonValue json = QJsonValue::fromVariant(value);
    return QString::fromUtf8(json.isArray() ? QJsonDocument(json.toArray()).toJson(QJsonDocument::Compact) : QJsonDocument(json.toObject()).toJson(QJsonDocument::Compact));
}

QString IpcHandler::call(const QString& function, const QStringList& arguments, bool& ok) {
    ok = false;
    for (const QMetaMethod& method : functionsOf(this)) {
        if (QString::fromUtf8(method.name()) != function) continue;
        if (method.parameterCount() != arguments.size()) return QStringLiteral("%1 takes %2 arguments, got %3").arg(function).arg(method.parameterCount()).arg(arguments.size());
        QVariantList values;
        for (int i = 0; i < arguments.size(); i++) {
            QVariant value = arguments[i];
            const QMetaType type = method.parameterMetaType(i);
            if (type != QMetaType::fromType<QVariant>() && !value.convert(type)) return QStringLiteral("\"%1\" is not of type %2").arg(arguments[i], typeName(type));
            values.append(value);
        }
        QVariant result(method.returnMetaType() == QMetaType::fromType<void>() ? QMetaType() : method.returnMetaType());
        const bool variant = method.returnMetaType() == QMetaType::fromType<QVariant>();
        void* args[11] = {variant ? static_cast<void*>(&result) : result.data()};
        for (int i = 0; i < values.size() && i < 10; i++) args[i + 1] = method.parameterMetaType(i) == QMetaType::fromType<QVariant>() ? static_cast<void*>(&values[i]) : values[i].data();
        QMetaObject::metacall(this, QMetaObject::InvokeMetaMethod, method.methodIndex(), args);
        ok = true;
        return toText(result);
    }
    return QStringLiteral("%1 has no function %2").arg(m_target, function);
}

QString IpcHandler::get(const QString& property, bool& ok) const {
    const int at = metaObject()->indexOfProperty(property.toUtf8());
    ok = at >= IpcHandler::staticMetaObject.propertyCount();
    return ok ? toText(metaObject()->property(at).read(this)) : QStringLiteral("%1 has no property %2").arg(m_target, property);
}

// Server

IpcServer::IpcServer(const QString& name, QObject* parent) : QObject(parent) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket* socket = m_server.nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            const auto read = [this, socket] {
                if (!socket->canReadLine()) return;
                socket->write(QJsonDocument(answer(QJsonDocument::fromJson(socket->readLine()).object())).toJson(QJsonDocument::Compact) + '\n');
                socket->flush();
            };
            connect(socket, &QLocalSocket::readyRead, this, read);
            read();
        }
    });
    if (!m_server.listen(name)) qWarning().noquote() << "The command line can't reach this shell:" << m_server.errorString();
}

QJsonObject IpcServer::answer(const QJsonObject& request) {
    const QString what = request["do"].toString();
    bool ok = true;
    QString text;
    if (what == u"about") {
        text = QStringLiteral("%1  %2").arg(QCoreApplication::applicationPid()).arg(QDir::toNativeSeparators(Shell::instance()->file()));
    } else if (what == u"quit") {
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
    } else if (what == u"reload") {
        Shell::instance()->reload(request["hard"].toBool());
    } else if (what == u"show") {
        text = IpcHandler::describe();
    } else if (what == u"call" || what == u"get") {
        IpcHandler* handler = IpcHandler::find(request["target"].toString());
        QStringList arguments;
        for (const QJsonValue& value : request["arguments"].toArray()) arguments.append(value.toString());
        if (!handler) {
            ok = false;
            text = QStringLiteral("There is no target %1. `winshell ipc show` lists them").arg(request["target"].toString());
        } else {
            text = what == u"call" ? handler->call(request["name"].toString(), arguments, ok) : handler->get(request["name"].toString(), ok);
        }
    }
    return {{"ok", ok}, {"text", text}};
}

bool IpcServer::isTaken(const QString& name) {
    QLocalSocket socket;
    socket.connectToServer(name);
    return socket.waitForConnected(300);
}

bool IpcServer::ask(const QString& name, const QJsonObject& request, QJsonObject& reply) {
    QLocalSocket socket;
    socket.connectToServer(name);
    if (!socket.waitForConnected(1000)) return false;
    socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    socket.flush();
    while (!socket.canReadLine())
        if (!socket.waitForReadyRead(10000)) return false;
    reply = QJsonDocument::fromJson(socket.readLine()).object();
    return true;
}
