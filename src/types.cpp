#include "types.h"

#include "model.h"

QVariantList modelValues(const QVariant& model) {
    QVariant value = model;
    if (value.metaType() == QMetaType::fromType<QJSValue>()) value = value.value<QJSValue>().toVariant();
    if (auto* object = value.value<QObject*>()) {
        QVariantList list;
        if (auto* objects = qobject_cast<ObjectModel*>(object)) {
            for (QObject* o : objects->values()) list.append(QVariant::fromValue(o));
            return list;
        }
        if (auto* script = qobject_cast<ScriptModel*>(object)) {
            for (int i = 0; i < script->count(); i++) list.append(script->data(script->index(i), Qt::UserRole));
            return list;
        }
        return {value};
    }
    if (value.metaType() == QMetaType::fromType<int>() || value.metaType() == QMetaType::fromType<double>()) {
        QVariantList list;
        for (int i = 0; i < value.toInt(); i++) list.append(i);
        return list;
    }
    if (value.metaType() != QMetaType::fromType<QString>() && value.canConvert<QVariantList>()) return value.toList();
    return value.isValid() && !value.isNull() ? QVariantList{value} : QVariantList();
}

// Variants

Variants::~Variants() {
    for (const Entry& entry : std::as_const(m_entries)) delete entry.object;
}

void Variants::setDelegate(QQmlComponent* delegate) {
    if (delegate == m_delegate) return;
    m_delegate = delegate;
    for (const Entry& entry : std::exchange(m_entries, {}))
        if (entry.object) entry.object->deleteLater();
    Q_EMIT delegateChanged();
    sync();
}

void Variants::setModel(const QVariant& model) {
    disconnect(m_watch);
    m_model = model;
    QObject* object = model.value<QObject*>();
    if (auto* objects = qobject_cast<ObjectModel*>(object)) m_watch = connect(objects, &ObjectModel::valuesChanged, this, &Variants::sync);
    if (auto* script = qobject_cast<ScriptModel*>(object)) m_watch = connect(script, &ScriptModel::valuesChanged, this, &Variants::sync);
    Q_EMIT modelChanged();
    sync();
}

QList<QObject*> Variants::instances() const {
    QList<QObject*> list;
    for (const Entry& entry : m_entries)
        if (entry.object) list.append(entry.object);
    return list;
}

void Variants::componentComplete() {
    m_complete = true;
    sync();
}

void Variants::sync() {
    if (!m_complete || !m_delegate) return;
    QList<Entry> old = std::exchange(m_entries, {});
    for (const QVariant& value : modelValues(m_model)) {
        const auto kept = std::find_if(old.begin(), old.end(), [&](const Entry& e) { return e.value == value; });
        if (kept != old.end()) {
            m_entries.append(*kept);
            old.erase(kept);
            continue;
        }
        QQmlContext* context = m_delegate->creationContext();
        QObject* object = m_delegate->createWithInitialProperties({{"modelData", value}}, context ? context : qmlContext(this));
        if (!object) {
            for (const QQmlError& error : m_delegate->errors()) qWarning().noquote() << error.toString();
            continue;
        }
        object->setParent(this);
        QJSEngine::setObjectOwnership(object, QJSEngine::CppOwnership);
        m_entries.append({value, object});
    }
    for (const Entry& entry : std::as_const(old))
        if (entry.object) entry.object->deleteLater();
    Q_EMIT instancesChanged();
}

// LazyLoader

class LazyLoader::Incubator : public QQmlIncubator {
public:
    explicit Incubator(LazyLoader* loader) : QQmlIncubator(Asynchronous), m_loader(loader) {}
    void statusChanged(Status status) override {
        if (status == Ready) {
            QObject* item = object();
            // Not from inside of the callback, that deletes this.
            QMetaObject::invokeMethod(m_loader, [loader = m_loader, item] { loader->finish(item); }, Qt::QueuedConnection);
        } else if (status == Error) {
            for (const QQmlError& error : errors()) qWarning().noquote() << error.toString();
        }
    }
    void setInitialState(QObject* item) override {
        item->setParent(m_loader);
        QJSEngine::setObjectOwnership(item, QJSEngine::CppOwnership);
    }

private:
    LazyLoader* m_loader;
};

LazyLoader::LazyLoader(QObject* parent) : QObject(parent) {}

LazyLoader::~LazyLoader() {
    m_incubator.reset();
    delete m_item;
}

void LazyLoader::componentComplete() {
    m_complete = true;
    if (m_wantActive) begin(false);
    else if (m_wantLoading) begin(true);
}

QObject* LazyLoader::item() {
    if (m_incubator && m_incubator->isLoading()) {
        m_incubator->forceCompletion();
        finish(m_incubator->object());
    } else if (isLoading()) {
        begin(false);
    }
    return m_item;
}

void LazyLoader::setActive(bool active) {
    m_wantActive = active;
    if (!m_complete) return;
    if (!active) clear();
    else if (m_incubator) item();
    else if (!m_item) begin(false);
}

void LazyLoader::setLoading(bool loading) {
    const bool was = isLoading();
    m_wantLoading = loading;
    if (!m_complete) return;
    if (loading && !m_item && !m_incubator) begin(true);
    if (!loading) m_incubator.reset();
    if (was && !loading) Q_EMIT loadingChanged();
}

bool LazyLoader::isLoading() const {
    return m_incubator || (m_wantLoading && m_component && m_component->isLoading());
}

void LazyLoader::begin(bool async) {
    const auto load = [&] { m_component = new QQmlComponent(qmlEngine(this), qmlContext(this)->resolvedUrl(m_source), async ? QQmlComponent::Asynchronous : QQmlComponent::PreferSynchronous, this); };
    if (!m_component && !m_source.isEmpty()) load();
    if (!m_component) return;
    if (m_component->isLoading() && !async) {
        // Another one that waits for the file.
        delete m_component;
        load();
    }
    if (m_component->isLoading()) {
        connect(m_component, &QQmlComponent::statusChanged, this, &LazyLoader::read, Qt::UniqueConnection);
        Q_EMIT loadingChanged();
        return;
    }
    if (m_component->isError()) {
        for (const QQmlError& error : m_component->errors()) qWarning().noquote() << error.toString();
        return;
    }
    QQmlContext* context = m_component->creationContext() ? m_component->creationContext() : qmlContext(this);
    if (async) {
        m_incubator = std::make_unique<Incubator>(this);
        m_component->create(*m_incubator, context);
        Q_EMIT loadingChanged();
        return;
    }
    QObject* item = m_component->create(context);
    if (!item) {
        for (const QQmlError& error : m_component->errors()) qWarning().noquote() << error.toString();
        return;
    }
    item->setParent(this);
    QJSEngine::setObjectOwnership(item, QJSEngine::CppOwnership);
    finish(item);
}

void LazyLoader::read() {
    if (!m_wantLoading || m_item || m_incubator) return;
    begin(true);
    if (!isLoading()) Q_EMIT loadingChanged();
}

void LazyLoader::finish(QObject* item) {
    if (m_item == item) return;
    const bool wasLoading = m_incubator != nullptr;
    m_incubator.reset();
    m_item = item;
    if (wasLoading) Q_EMIT loadingChanged();
    Q_EMIT itemChanged();
    Q_EMIT activeChanged();
}

void LazyLoader::clear() {
    setLoading(false);
    if (!m_item) return;
    m_item->deleteLater();
    m_item = nullptr;
    Q_EMIT itemChanged();
    Q_EMIT activeChanged();
}

// PersistentProperties

QHash<QString, PersistentProperties*> PersistentProperties::s_live;

PersistentProperties::~PersistentProperties() {
    if (s_live.value(m_id) == this) s_live.remove(m_id);
}

void PersistentProperties::componentComplete() {
    PersistentProperties* old = s_live.value(m_id);
    // The one of the shell that is being replaced is still there while this one loads.
    if (old && qmlEngine(old) != qmlEngine(this)) {
        const QMetaObject* type = old->metaObject();
        for (int i = staticMetaObject.propertyCount(); i < type->propertyCount(); i++) {
            QVariant value = type->property(i).read(old);
            if (value.metaType() == QMetaType::fromType<QJSValue>()) value = value.value<QJSValue>().toVariant();
            if (value.value<QObject*>()) continue;
            const int at = metaObject()->indexOfProperty(type->property(i).name());
            if (at >= 0) metaObject()->property(at).write(this, value);
        }
        Q_EMIT reloaded();
    }
    if (!m_id.isEmpty()) s_live.insert(m_id, this);
    Q_EMIT loaded();
}

// SystemClock

SystemClock::SystemClock(QObject* parent) : QObject(parent) {
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &SystemClock::tick);
    tick();
}

void SystemClock::setEnabled(bool enabled) {
    if (enabled == m_enabled) return;
    m_enabled = enabled;
    enabled ? tick() : m_timer.stop();
    Q_EMIT enabledChanged();
}

void SystemClock::setPrecision(Precision precision) {
    if (precision == m_precision) return;
    m_precision = precision;
    Q_EMIT precisionChanged();
    if (m_enabled) tick();
}

void SystemClock::tick() {
    const QDateTime now = QDateTime::currentDateTime();
    const QTime t = now.time();
    const QTime shown(t.hour(), m_precision >= Minutes ? t.minute() : 0, m_precision >= Seconds ? t.second() : 0);
    const QDateTime next(now.date(), shown);
    if (next != m_date) {
        m_date = next;
        Q_EMIT dateChanged();
    }
    const int length = m_precision == Seconds ? 1000 : m_precision == Minutes ? 60'000 : 3'600'000;
    // At most a minute, the PC may sleep or change its clock.
    m_timer.start(qMin(60'000, length - t.msecsSinceStartOfDay() % length + 1));
}

// Region

bool Region::contains(const QPointF& point) const {
    const QRectF rect = m_item ? m_item->mapRectToScene(QRectF(0, 0, m_item->width(), m_item->height())) : QRectF(m_x, m_y, m_width, m_height);
    bool inside = rect.contains(point) && !rect.isEmpty() && (!m_item || m_item->isVisible());
    if (inside && m_shape == Ellipse) {
        const QPointF d = point - rect.center();
        const qreal a = d.x() / (rect.width() / 2), b = d.y() / (rect.height() / 2);
        inside = a * a + b * b <= 1;
    } else if (inside && m_radius > 0) {
        const qreal r = qMin(m_radius, qMin(rect.width(), rect.height()) / 2);
        const qreal dx = qMax(0.0, qMax(rect.left() + r - point.x(), point.x() - rect.right() + r));
        const qreal dy = qMax(0.0, qMax(rect.top() + r - point.y(), point.y() - rect.bottom() + r));
        inside = dx * dx + dy * dy <= r * r;
    }
    for (const Region* region : m_regions) {
        if (!region) continue;
        const bool other = region->contains(point);
        switch (region->m_intersection) {
        case Combine: inside = inside || other; break;
        case Subtract: inside = inside && !other; break;
        case Intersect: inside = inside && other; break;
        case Xor: inside = inside != other; break;
        }
    }
    return inside;
}
