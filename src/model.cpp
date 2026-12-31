#include "model.h"

QVariant ObjectModel::data(const QModelIndex& index, int role) const {
    return role == Qt::UserRole ? QVariant::fromValue(m_items.value(index.row())) : QVariant();
}

void ObjectModel::insert(int at, QObject* object) {
    beginInsertRows({}, at, at);
    m_items.insert(at, object);
    endInsertRows();
    Q_EMIT objectInserted(object, at);
    Q_EMIT valuesChanged();
}

void ObjectModel::remove(QObject* object) {
    const int at = indexOf(object);
    if (at < 0) return;
    beginRemoveRows({}, at, at);
    m_items.removeAt(at);
    endRemoveRows();
    Q_EMIT objectRemoved(object, at);
    Q_EMIT valuesChanged();
}

void ObjectModel::sync(const QList<QObject*>& next) {
    if (next == m_items) return;
    for (QObject* old : QList(m_items))
        if (!next.contains(old)) remove(old);
    bool moved = false;
    for (int i = 0; i < next.size(); i++) {
        const int at = int(m_items.indexOf(next[i]));
        if (at < 0) {
            insert(i, next[i]);
        } else if (at != i) {
            beginMoveRows({}, at, at, {}, i);
            m_items.move(at, i);
            endMoveRows();
            moved = true;
        }
    }
    if (moved) Q_EMIT valuesChanged();
}

QVariant ScriptModel::data(const QModelIndex& index, int role) const {
    return role == Qt::UserRole ? QVariant::fromValue(m_items.value(index.row())) : QVariant();
}

bool ScriptModel::same(const QJSValue& a, const QJSValue& b) const {
    if (a.strictlyEquals(b)) return true;
    return !m_key.isEmpty() && a.isObject() && b.isObject() && a.property(m_key).strictlyEquals(b.property(m_key));
}

void ScriptModel::setValues(const QJSValue& values) {
    m_values = values;
    QList<QJSValue> next;
    const quint32 length = values.property("length").toUInt();
    for (quint32 i = 0; i < length; i++) next.append(values.property(i));

    const auto find = [&](const QList<QJSValue>& list, const QJSValue& value, qsizetype from) {
        for (qsizetype i = from; i < list.size(); i++)
            if (same(list[i], value)) return i;
        return qsizetype(-1);
    };
    for (int i = int(m_items.size()) - 1; i >= 0; i--)
        if (find(next, m_items[i], 0) < 0) {
            beginRemoveRows({}, i, i);
            m_items.removeAt(i);
            endRemoveRows();
        }
    for (int i = 0; i < next.size(); i++) {
        const int at = int(find(m_items, next[i], i));
        if (at < 0) {
            beginInsertRows({}, i, i);
            m_items.insert(i, next[i]);
            endInsertRows();
            continue;
        }
        if (at != i) {
            beginMoveRows({}, at, at, {}, i);
            m_items.move(at, i);
            endMoveRows();
        }
        if (!m_items[i].strictlyEquals(next[i])) {
            m_items[i] = next[i];
            Q_EMIT dataChanged(index(i), index(i));
        }
    }
    // The same value more than once.
    if (m_items.size() > next.size()) {
        beginRemoveRows({}, int(next.size()), int(m_items.size()) - 1);
        m_items.resize(next.size());
        endRemoveRows();
    }
    Q_EMIT valuesChanged();
}
