#pragma once
#include "model.h"
#include "native.h"

/// What a program sent to the notification centre.
class Notification : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("In Notifications.model")
    Q_PROPERTY(int id READ id CONSTANT)
    Q_PROPERTY(QString appId READ appId CONSTANT)
    Q_PROPERTY(QString appName READ appName CONSTANT)
    Q_PROPERTY(QString appIcon READ appIcon CONSTANT)
    Q_PROPERTY(QString summary READ summary CONSTANT)
    Q_PROPERTY(QString body READ body CONSTANT)
    Q_PROPERTY(QDateTime time READ time CONSTANT)
    // For scripts written for Quickshell. Windows doesn't tell these, those of the shell have them.
    Q_PROPERTY(bool tracked MEMBER m_tracked NOTIFY trackedChanged)
    Q_PROPERTY(QString image READ image CONSTANT)
    Q_PROPERTY(QVariantList actions READ actions CONSTANT)
    Q_PROPERTY(int urgency READ urgency CONSTANT)
    Q_PROPERTY(int expireTimeout READ timeout CONSTANT)
    Q_PROPERTY(QVariantMap hints READ hints CONSTANT)

public:
    struct Data {
        quint32 id = 0;
        QString appId, appName, summary, body;
        QDateTime time;
        // Only of those the shell sent.
        bool own = false;
        QString icon, image;
        int urgency = 1, timeout = -1;
        QVariantMap hints;
    };
    Notification(const Data& data, QObject* parent) : QObject(parent), m_data(data) {}
    const Data& data() const { return m_data; }
    int id() const { return int(m_data.id); }
    QString appId() const { return m_data.appId; }
    QString appName() const { return m_data.appName; }
    QString appIcon() const;
    QString summary() const { return m_data.summary; }
    QString body() const { return m_data.body; }
    QDateTime time() const { return m_data.time; }
    QString image() const { return m_data.image; }
    QVariantList actions() const { return {}; }
    int urgency() const { return m_data.urgency; }
    int timeout() const { return m_data.timeout; }
    QVariantMap hints() const { return m_data.hints; }
    /// Also takes it out of the notification centre of Windows.
    Q_INVOKABLE void dismiss();
    Q_INVOKABLE void expire() { dismiss(); }
    /// Opens the program that sent it.
    Q_INVOKABLE void activate();

Q_SIGNALS:
    void trackedChanged();
    void closed();

private:
    Data m_data;
    bool m_tracked = true;
};

/// The notification centre of Windows.
class Notifications : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Notifications)
    /// Newest first.
    Q_PROPERTY(ObjectModel* model READ model CONSTANT)
    /// False until someone allows it. Settings, Privacy, Notifications.
    Q_PROPERTY(bool allowed READ isAllowed NOTIFY allowedChanged)
    /// Windows doesn't show its own popups while it's on. They still arrive here.
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb WRITE setDoNotDisturb NOTIFY doNotDisturbChanged)

public:
    ObjectModel* model() { return &m_model; }
    bool isAllowed() const { return m_allowed; }
    bool doNotDisturb() const { return m_quiet; }
    void setDoNotDisturb(bool on);
    Q_INVOKABLE void clear();
    /// One of the shell itself, that only the shell sees. `options` can have appName, icon, image, urgency from 0 to 2 and timeout in milliseconds.
    Q_INVOKABLE Notification* send(const QString& summary, const QString& body = {}, const QVariantMap& options = {});

Q_SIGNALS:
    void notification(Notification* notification);
    void allowedChanged();
    void doNotDisturbChanged();

private:
    friend class Notification;
    void take(const QList<Notification::Data>& now);
    void drop(quint32 id);
    ObjectModel m_model;
    QThreadPool m_work;
    QTimer m_timer;
    bool m_allowed = false, m_quiet = false, m_first = true, m_busy = false;
};
