#pragma once
#include "pch.h"

/// A list of objects as a model for views and, with `values`, for scripts.
class ObjectModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Comes from the services")
    Q_PROPERTY(QList<QObject*> values READ values NOTIFY valuesChanged)
    Q_PROPERTY(int count READ count NOTIFY valuesChanged)

public:
    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(m_items.size()); }
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "modelData"}}; }

    const QList<QObject*>& values() const { return m_items; }
    int count() const { return int(m_items.size()); }
    Q_INVOKABLE int indexOf(QObject* object) const { return int(m_items.indexOf(object)); }
    Q_INVOKABLE QObject* get(int index) const { return m_items.value(index); }

    void insert(int at, QObject* object);
    void append(QObject* object) { insert(count(), object); }
    void remove(QObject* object);
    /// Takes the order of `next`. Objects that stay keep their delegates.
    void sync(const QList<QObject*>& next);

Q_SIGNALS:
    void valuesChanged();
    void objectInserted(QObject* object, int index);
    void objectRemoved(QObject* object, int index);

private:
    QList<QObject*> m_items;
};

/// The same for values made by a script. Only what differs is inserted, removed or moved.
class ScriptModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QJSValue values READ values WRITE setValues NOTIFY valuesChanged)
    /// Property that tells whether two objects are the same one. Without it they have to be identical.
    Q_PROPERTY(QString objectProp MEMBER m_key NOTIFY objectPropChanged)
    Q_PROPERTY(int count READ count NOTIFY valuesChanged)

public:
    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(m_items.size()); }
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "modelData"}}; }

    int count() const { return int(m_items.size()); }
    QJSValue values() const { return m_values; }
    void setValues(const QJSValue& values);

Q_SIGNALS:
    void valuesChanged();
    void objectPropChanged();

private:
    bool same(const QJSValue& a, const QJSValue& b) const;
    QJSValue m_values;
    QList<QJSValue> m_items;
    QString m_key;
};
