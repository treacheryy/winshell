#pragma once
#include "model.h"
#include "native.h"

/// A virtual desktop.
class Workspace : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("In Workspaces.model")
    Q_PROPERTY(QString id READ id CONSTANT)
    /// Counts from 1.
    Q_PROPERTY(int index READ index NOTIFY changed)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(bool active READ active NOTIFY changed)

public:
    Workspace(const QUuid& id, QObject* parent) : QObject(parent), m_id(id) {}
    QUuid uuid() const { return m_id; }
    QString id() const { return m_id.toString(); }
    int index() const { return m_index; }
    QString name() const { return m_name.isEmpty() ? QString::number(m_index) : m_name; }
    void setName(const QString& name);
    bool active() const { return m_active; }
    void update(int index, const QString& name, bool active);
    Q_INVOKABLE void activate();
    /// Its windows go to the one next to it.
    Q_INVOKABLE void remove();

Q_SIGNALS:
    void changed();

private:
    QUuid m_id;
    int m_index = 0;
    QString m_name;
    bool m_active = false;
};

struct DesktopCom;

/// The virtual desktops of Windows.
class Workspaces : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Workspaces)
    Q_PROPERTY(ObjectModel* model READ model CONSTANT)
    Q_PROPERTY(Workspace* active READ active NOTIFY activeChanged)
    /// Whether windows can be moved and desktops renamed. Only on versions of Windows this knows.
    Q_PROPERTY(bool complete READ isComplete CONSTANT)

public:
    ObjectModel* model() { return &m_model; }
    Workspace* active() const { return m_active; }
    bool isComplete();
    Q_INVOKABLE void create();
    Q_INVOKABLE void next() { step(1); }
    Q_INVOKABLE void previous() { step(-1); }

    /// Null for windows that are on all of them.
    Workspace* of(HWND window) const;
    bool isCurrent(HWND window) const;
    void activate(Workspace* workspace);
    void remove(Workspace* workspace);
    void rename(Workspace* workspace, const QString& name);
    void move(HWND window, Workspace* workspace);

Q_SIGNALS:
    void activeChanged();

private:
    void step(int by);
    void arm();
    void read();
    ObjectModel m_model;
    QPointer<Workspace> m_active;
    std::shared_ptr<DesktopCom> m_com;
    HKEY m_key = nullptr;
    HANDLE m_event = nullptr;
};
