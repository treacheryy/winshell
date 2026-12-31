#pragma once
#include "pch.h"

/// Groups objects that aren't items.
class Scope : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_CLASSINFO("DefaultProperty", "children")
    Q_PROPERTY(QQmlListProperty<QObject> children READ children CONSTANT)

public:
    using QObject::QObject;
    QQmlListProperty<QObject> children() { return {this, &m_children}; }
    void classBegin() override {}
    void componentComplete() override {}

private:
    QList<QObject*> m_children;
};

/// The outermost object of shell.qml.
class ShellRoot : public Scope {
    Q_OBJECT
    QML_ELEMENT
public:
    using Scope::Scope;
};

/// Root of a file with `pragma Singleton`.
class Singleton : public Scope {
    Q_OBJECT
    QML_ELEMENT
public:
    using Scope::Scope;
};

/// Makes one `delegate` for each value of `model` and gives it the value as `modelData`.
class Variants : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_CLASSINFO("DefaultProperty", "delegate")
    Q_PROPERTY(QQmlComponent* delegate MEMBER m_delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(QVariant model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QList<QObject*> instances READ instances NOTIFY instancesChanged)

public:
    using QObject::QObject;
    ~Variants() override;
    void setDelegate(QQmlComponent* delegate);
    QVariant model() const { return m_model; }
    void setModel(const QVariant& model);
    QList<QObject*> instances() const;
    void classBegin() override {}
    void componentComplete() override;

Q_SIGNALS:
    void delegateChanged();
    void modelChanged();
    void instancesChanged();

private:
    struct Entry {
        QVariant value;
        QPointer<QObject> object;
    };
    void sync();
    QQmlComponent* m_delegate = nullptr;
    QVariant m_model;
    QMetaObject::Connection m_watch;
    QList<Entry> m_entries;
    bool m_complete = false;
};

/// Makes its component when it's needed, right away with `active` or in the background with `loading`.
class LazyLoader : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_CLASSINFO("DefaultProperty", "component")
    Q_PROPERTY(QObject* item READ item NOTIFY itemChanged)
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool activeAsync READ isActive WRITE setActiveAsync NOTIFY activeChanged)
    Q_PROPERTY(bool loading READ isLoading WRITE setLoading NOTIFY loadingChanged)
    Q_PROPERTY(QQmlComponent* component MEMBER m_component NOTIFY componentChanged)
    Q_PROPERTY(QUrl source MEMBER m_source NOTIFY sourceChanged)

public:
    explicit LazyLoader(QObject* parent = nullptr);
    ~LazyLoader() override;
    /// Reading it finishes a load that is still going on.
    QObject* item();
    bool isActive() const { return m_item; }
    bool isLoading() const { return m_incubator != nullptr; }
    void setActive(bool active);
    void setActiveAsync(bool active) { active ? setLoading(true) : setActive(false); }
    void setLoading(bool loading);
    void classBegin() override {}
    void componentComplete() override;

Q_SIGNALS:
    void itemChanged();
    void activeChanged();
    void loadingChanged();
    void componentChanged();
    void sourceChanged();

private:
    class Incubator;
    void begin(bool async);
    void finish(QObject* item);
    void clear();
    QPointer<QObject> m_item;
    std::unique_ptr<Incubator> m_incubator;
    QQmlComponent* m_component = nullptr;
    QUrl m_source;
    bool m_complete = false, m_wantActive = false, m_wantLoading = false;
};

/// Its properties keep their values when the shell is loaded again.
class PersistentProperties : public Scope {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString reloadableId MEMBER m_id)

public:
    using Scope::Scope;
    ~PersistentProperties() override;
    void componentComplete() override;

Q_SIGNALS:
    void loaded();
    void reloaded();

private:
    static QHash<QString, PersistentProperties*> s_live;
    QString m_id;
};

/// The time, on the second, the minute or the hour.
class SystemClock : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(Precision precision READ precision WRITE setPrecision NOTIFY precisionChanged)
    Q_PROPERTY(QDateTime date READ date NOTIFY dateChanged)
    Q_PROPERTY(int hours READ hours NOTIFY dateChanged)
    Q_PROPERTY(int minutes READ minutes NOTIFY dateChanged)
    Q_PROPERTY(int seconds READ seconds NOTIFY dateChanged)

public:
    enum Precision { Hours = 1, Minutes = 2, Seconds = 3 };
    Q_ENUM(Precision)

    explicit SystemClock(QObject* parent = nullptr);
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    Precision precision() const { return m_precision; }
    void setPrecision(Precision precision);
    QDateTime date() const { return m_date; }
    int hours() const { return m_date.time().hour(); }
    int minutes() const { return m_date.time().minute(); }
    int seconds() const { return m_date.time().second(); }

Q_SIGNALS:
    void enabledChanged();
    void precisionChanged();
    void dateChanged();

private:
    void tick();
    QTimer m_timer;
    QDateTime m_date;
    Precision m_precision = Seconds;
    bool m_enabled = true;
};

/// A part of a window, made of an item or a rectangle and the regions inside it.
class Region : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_CLASSINFO("DefaultProperty", "regions")
    Q_PROPERTY(QQuickItem* item MEMBER m_item NOTIFY changed)
    Q_PROPERTY(qreal x MEMBER m_x NOTIFY changed)
    Q_PROPERTY(qreal y MEMBER m_y NOTIFY changed)
    Q_PROPERTY(qreal width MEMBER m_width NOTIFY changed)
    Q_PROPERTY(qreal height MEMBER m_height NOTIFY changed)
    Q_PROPERTY(qreal radius MEMBER m_radius NOTIFY changed)
    Q_PROPERTY(Shape shape MEMBER m_shape NOTIFY changed)
    Q_PROPERTY(Intersection intersection MEMBER m_intersection NOTIFY changed)
    Q_PROPERTY(QQmlListProperty<Region> regions READ regions CONSTANT)

public:
    enum Shape { Rect, Ellipse };
    Q_ENUM(Shape)
    enum Intersection { Combine, Subtract, Intersect, Xor };
    Q_ENUM(Intersection)

    using QObject::QObject;
    QQmlListProperty<Region> regions() { return {this, &m_regions}; }
    Q_INVOKABLE bool contains(const QPointF& point) const;

Q_SIGNALS:
    void changed();

private:
    QPointer<QQuickItem> m_item;
    qreal m_x = 0, m_y = 0, m_width = 0, m_height = 0, m_radius = 0;
    Shape m_shape = Rect;
    Intersection m_intersection = Combine;
    QList<Region*> m_regions;
};

/// Sides of a rectangle, for popups.
namespace edges {
Q_NAMESPACE
QML_NAMED_ELEMENT(Edges)
enum Edge { None = 0, Top = 1, Left = 2, Right = 4, Bottom = 8 };
Q_DECLARE_FLAGS(Flags, Edge)
Q_ENUM_NS(Edge)
Q_FLAG_NS(Flags)
}
Q_DECLARE_OPERATORS_FOR_FLAGS(edges::Flags)

/// A length for each side.
class Margins {
    Q_GADGET
    QML_VALUE_TYPE(margins)
    Q_PROPERTY(int left MEMBER left)
    Q_PROPERTY(int right MEMBER right)
    Q_PROPERTY(int top MEMBER top)
    Q_PROPERTY(int bottom MEMBER bottom)
public:
    int left = 0, right = 0, top = 0, bottom = 0;
    bool operator==(const Margins&) const = default;
};

class Anchors {
    Q_GADGET
    QML_VALUE_TYPE(panelAnchors)
    Q_PROPERTY(bool left MEMBER left)
    Q_PROPERTY(bool right MEMBER right)
    Q_PROPERTY(bool top MEMBER top)
    Q_PROPERTY(bool bottom MEMBER bottom)
public:
    bool left = false, right = false, top = false, bottom = false;
    bool operator==(const Anchors&) const = default;
};

/// What a script passed as a model, as values.
QVariantList modelValues(const QVariant& model);
