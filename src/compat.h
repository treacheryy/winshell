#pragma once
#include "notifications.h"
#include "panel.h"
#include "popup.h"

/// Makes the types known under the names Quickshell has for them, so that shells written for it need fewer changes.
void registerQuickshell();

class LayershellAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(Layer::Enum layer READ layer WRITE setLayer NOTIFY changed)
    Q_PROPERTY(KeyboardFocus::Enum keyboardFocus READ keyboardFocus WRITE setKeyboardFocus NOTIFY changed)
    Q_PROPERTY(ExclusionMode::Enum exclusionMode READ exclusionMode WRITE setExclusionMode NOTIFY changed)
    Q_PROPERTY(int exclusiveZone READ exclusiveZone WRITE setExclusiveZone NOTIFY changed)
    Q_PROPERTY(QString namespace MEMBER m_name NOTIFY changed)

public:
    explicit LayershellAttached(PanelWindow* panel);
    Layer::Enum layer() const { return m_panel->layer(); }
    void setLayer(Layer::Enum layer) { m_panel->setLayer(layer); }
    KeyboardFocus::Enum keyboardFocus() const { return m_panel->keyboardFocus(); }
    void setKeyboardFocus(KeyboardFocus::Enum focus) { m_panel->setKeyboardFocus(focus); }
    ExclusionMode::Enum exclusionMode() const { return m_panel->exclusionMode(); }
    void setExclusionMode(ExclusionMode::Enum mode) { m_panel->setExclusionMode(mode); }
    int exclusiveZone() const { return m_panel->exclusiveZone(); }
    void setExclusiveZone(int zone) { m_panel->setExclusiveZone(zone); }

Q_SIGNALS:
    void changed();

private:
    PanelWindow* m_panel;
    QString m_name;
};

class Layershell : public PanelWindow {
    Q_OBJECT
    QML_ATTACHED(LayershellAttached)
    Q_PROPERTY(QString namespace MEMBER m_name NOTIFY nameChanged)

public:
    static LayershellAttached* qmlAttachedProperties(QObject* object);

Q_SIGNALS:
    void nameChanged();

private:
    QString m_name;
};

namespace NotificationUrgency {
Q_NAMESPACE
enum Enum { Low, Normal, Critical };
Q_ENUM_NS(Enum)
}

namespace TrayStatus {
Q_NAMESPACE
enum Enum { Passive, Active, NeedsAttention };
Q_ENUM_NS(Enum)
}

/// What Windows can't do is only there so that it can be set.
class NotificationServer : public QObject {
    Q_OBJECT
    Q_PROPERTY(ObjectModel* trackedNotifications READ tracked CONSTANT)
    Q_PROPERTY(bool keepOnReload MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool persistenceSupported MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool bodySupported MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool bodyMarkupSupported MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool bodyHyperlinksSupported MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool bodyImagesSupported MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool actionsSupported MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool actionIconsSupported MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool imageSupported MEMBER m_unused NOTIFY unusedChanged)

public:
    explicit NotificationServer(QObject* parent = nullptr) : QObject(parent) { connect(Notifications::instance(), &Notifications::notification, this, &NotificationServer::notification); }
    ObjectModel* tracked() const { return Notifications::instance()->model(); }

Q_SIGNALS:
    void notification(Notification* notification);
    void unusedChanged();

private:
    bool m_unused = false;
};

class ObjectTracker : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariant objects MEMBER m_objects NOTIFY objectsChanged)
public:
    using QObject::QObject;
Q_SIGNALS:
    void objectsChanged();

private:
    QVariant m_objects;
};

class MenuAnchor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject* menu MEMBER m_menu NOTIFY menuChanged)
    Q_PROPERTY(PopupAnchor* anchor READ anchor CONSTANT)
    Q_PROPERTY(bool visible READ visible CONSTANT)

public:
    explicit MenuAnchor(QObject* parent = nullptr);
    PopupAnchor* anchor() const { return m_anchor; }
    bool visible() const { return false; }
    Q_INVOKABLE void open();
    Q_INVOKABLE void close() {}

Q_SIGNALS:
    void menuChanged();

private:
    QPointer<QObject> m_menu;
    PopupAnchor* m_anchor;
};
