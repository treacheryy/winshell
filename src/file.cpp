#include "file.h"

// JSON

static QJsonValue toJson(const QVariant& given) {
    QVariant value = given;
    if (value.metaType() == QMetaType::fromType<QJSValue>()) value = value.value<QJSValue>().toVariant();
    if (const auto* object = qobject_cast<JsonObject*>(value.value<QObject*>())) return object->save();
    if (value.metaType() == QMetaType::fromType<QColor>()) return value.value<QColor>().name(value.value<QColor>().alpha() < 255 ? QColor::HexArgb : QColor::HexRgb);
    return QJsonValue::fromVariant(value);
}

QJsonObject JsonObject::save() const {
    QJsonObject json;
    const QMetaObject* type = metaObject();
    for (int i = JsonObject::staticMetaObject.propertyCount(); i < type->propertyCount(); i++) json.insert(QString::fromLatin1(type->property(i).name()), toJson(type->property(i).read(this)));
    return json;
}

void JsonObject::load(const QJsonObject& json) {
    const QMetaObject* type = metaObject();
    for (int i = JsonObject::staticMetaObject.propertyCount(); i < type->propertyCount(); i++) {
        const QMetaProperty property = type->property(i);
        const auto it = json.constFind(QString::fromLatin1(property.name()));
        if (it == json.constEnd()) continue;
        if (auto* object = qobject_cast<JsonObject*>(property.read(this).value<QObject*>())) object->load(it->toObject());
        else if (!property.write(this, it->toVariant())) qmlWarning(this) << "Wrong kind of value in the file for " << property.name();
    }
}

void JsonObject::watch(QObject* receiver, const QMetaMethod& changed) {
    const QMetaObject* type = metaObject();
    for (int i = JsonObject::staticMetaObject.propertyCount(); i < type->propertyCount(); i++) {
        const QMetaProperty property = type->property(i);
        if (property.hasNotifySignal()) connect(this, property.notifySignal(), receiver, changed);
        if (auto* object = qobject_cast<JsonObject*>(property.read(this).value<QObject*>())) object->watch(receiver, changed);
    }
}

// FileView

FileView::FileView(QObject* parent) : QObject(parent) {
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        // Programs that replace the file end the watch on it, so it starts again in a moment.
        QTimer::singleShot(50, this, [this] {
            watch();
            QFile file(m_path);
            if (file.open(QFile::ReadOnly) && file.readAll() != m_data) Q_EMIT fileChanged();
        });
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        watch();
        if (QFile::exists(m_path)) Q_EMIT fileChanged();
    });
}

void FileView::componentComplete() {
    m_complete = true;
    if (m_adapter) {
        // Once per turn of the event loop, however many properties change.
        m_adapter->watch(m_adapter, QMetaMethod::fromSignal(&JsonAdapter::changed));
        auto* once = new QTimer(this);
        once->setSingleShot(true);
        connect(m_adapter, &JsonAdapter::changed, once, [this, once] {
            if (!m_filling) once->start(0);
        });
        connect(once, &QTimer::timeout, this, &FileView::adapterUpdated);
    }
    reload();
}

void FileView::setPath(const QString& path) {
    const QString local = path.startsWith(u"file:") ? QUrl(path).toLocalFile() : path;
    if (local == m_path) return;
    m_path = local;
    Q_EMIT pathChanged();
    if (m_complete) reload();
}

void FileView::setWatchChanges(bool on) {
    if (on == m_watching) return;
    m_watching = on;
    watch();
    Q_EMIT watchChangesChanged();
}

void FileView::setAdapter(JsonAdapter* adapter) {
    if (adapter == m_adapter) return;
    m_adapter = adapter;
    Q_EMIT adapterChanged();
}

void FileView::watch() {
    if (const QStringList old = m_watcher.files() + m_watcher.directories(); !old.isEmpty()) m_watcher.removePaths(old);
    if (!m_watching || m_path.isEmpty()) return;
    // Until the file is there, the closest folder above it tells when it comes.
    QString path = m_path;
    while (!QFile::exists(path) && path != QFileInfo(path).absolutePath()) path = QFileInfo(path).absolutePath();
    m_watcher.addPath(path);
}

// shortcut: reads and writes on the main thread, use a thread when someone points this at a slow network drive.
void FileView::reload() {
    if (m_path.isEmpty()) return;
    watch();
    QFile file(m_path);
    const bool ok = file.open(QFile::ReadOnly);
    m_data = ok ? file.readAll() : QByteArray();
    if (ok != m_loaded) {
        m_loaded = ok;
        Q_EMIT loadedChanged();
    }
    Q_EMIT textChanged();
    if (!ok) {
        if (m_print && file.exists()) qmlWarning(this) << "Could not read " << m_path << ": " << file.errorString();
        Q_EMIT loadFailed(file.exists() ? FileViewError::Unknown : FileViewError::FileNotFound);
        return;
    }
    if (m_adapter) {
        QJsonParseError error;
        const QJsonDocument json = QJsonDocument::fromJson(m_data, &error);
        if (error.error) {
            qmlWarning(this) << m_path << " is not valid JSON: " << error.errorString();
        } else {
            m_filling = true;
            m_adapter->load(json.object());
            m_filling = false;
        }
    }
    Q_EMIT loaded();
}

void FileView::writeAdapter() {
    if (m_adapter) write(QJsonDocument(m_adapter->save()).toJson());
}

void FileView::write(const QByteArray& data) {
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    const auto save = [&](auto& file, auto finish) {
        if (file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && finish(file)) return QString();
        return file.errorString();
    };
    m_data = data;
    QString error;
    // Windows doesn't replace a file while someone reads it: a second shell, a virus scanner.
    for (int tries = 0; tries < 10; tries++) {
        if (tries) QThread::msleep(20);
        if (m_atomic) {
            QSaveFile file(m_path);
            error = save(file, [](QSaveFile& f) { return f.commit(); });
        } else {
            QFile file(m_path);
            error = save(file, [](QFile& f) { return f.flush(); });
        }
        if (error.isEmpty() || !QFile::exists(m_path)) break;
    }
    watch();
    if (!error.isEmpty()) {
        if (m_print) qmlWarning(this) << "Could not write " << m_path << ": " << error;
        Q_EMIT saveFailed(FileViewError::Unknown);
        return;
    }
    const bool fresh = !std::exchange(m_loaded, true);
    if (fresh) Q_EMIT loadedChanged();
    Q_EMIT textChanged();
    Q_EMIT saved();
    // Shells that write their settings file on the first start wait for this.
    if (fresh) Q_EMIT loaded();
}

// Files

Files::Files() = default;

static QString local(const QString& path) {
    return path.startsWith(u"file:") ? QUrl(path).toLocalFile() : path;
}

bool Files::exists(const QString& path) const {
    return QFileInfo::exists(local(path));
}

bool Files::isFolder(const QString& path) const {
    return QFileInfo(local(path)).isDir();
}

QStringList Files::list(const QString& folder, const QString& pattern) const {
    return QDir(local(folder)).entryList({pattern}, QDir::Files);
}

bool Files::makeFolder(const QString& path) const {
    return QDir().mkpath(local(path));
}

bool Files::remove(const QString& file) const {
    return QFile::remove(local(file));
}

QString Files::mimeType(const QString& file) const {
    return QMimeDatabase().mimeTypeForFile(local(file)).name();
}

QString Files::base64(const QString& file) const {
    QFile from(local(file));
    return from.open(QFile::ReadOnly) ? QString::fromLatin1(from.readAll().toBase64()) : QString();
}

QSize Files::imageSize(const QString& file) const {
    QImageReader reader(local(file));
    reader.setDecideFormatFromContent(true);
    return reader.size();
}

// Registry

HKEY registry::root(const QString& path, QString& rest) {
    QString at = path;
    at.replace(u'/', u'\\');
    rest = at.section(u'\\', 1);
    const QString top = at.section(u'\\', 0, 0).toUpper();
    if (top == u"HKCU" || top == u"HKEY_CURRENT_USER") return HKEY_CURRENT_USER;
    if (top == u"HKLM" || top == u"HKEY_LOCAL_MACHINE") return HKEY_LOCAL_MACHINE;
    if (top == u"HKCR" || top == u"HKEY_CLASSES_ROOT") return HKEY_CLASSES_ROOT;
    return nullptr;
}

QVariant registry::read(const QString& key, const QString& name) {
    QString rest;
    const HKEY top = root(key, rest);
    const std::wstring path = rest.toStdWString(), value = name.toStdWString();
    DWORD type = 0, size = 0;
    if (!top || RegGetValueW(top, path.c_str(), value.c_str(), RRF_RT_ANY | RRF_NOEXPAND, &type, nullptr, &size)) return {};
    QByteArray data(size, 0);
    if (RegGetValueW(top, path.c_str(), value.c_str(), RRF_RT_ANY | RRF_NOEXPAND, &type, data.data(), &size)) return {};
    data.truncate(size);
    const auto* text = reinterpret_cast<const wchar_t*>(data.constData());
    switch (type) {
    case REG_DWORD: return qFromLittleEndian<quint32>(data.constData());
    case REG_QWORD: return qFromLittleEndian<quint64>(data.constData());
    case REG_SZ:
    case REG_EXPAND_SZ: return QString::fromWCharArray(text);
    case REG_MULTI_SZ: return QString::fromWCharArray(text, size / sizeof(wchar_t)).split(QChar(0), Qt::SkipEmptyParts);
    default: return data;
    }
}

LSTATUS registry::write(const QString& key, const QString& name, const QVariant& given) {
    QString rest;
    const HKEY top = root(key, rest);
    if (!top) return ERROR_INVALID_PARAMETER;
    const std::wstring path = rest.toStdWString(), value = name.toStdWString();
    if (given.metaType() == QMetaType::fromType<bool>() || (given.canConvert<double>() && given.metaType() != QMetaType::fromType<QString>())) {
        // Colours are often larger than an int.
        const auto number = DWORD(given.toLongLong());
        return RegSetKeyValueW(top, path.c_str(), value.c_str(), REG_DWORD, &number, sizeof number);
    }
    if (given.metaType() == QMetaType::fromType<QByteArray>()) {
        const QByteArray data = given.toByteArray();
        return RegSetKeyValueW(top, path.c_str(), value.c_str(), REG_BINARY, data.constData(), DWORD(data.size()));
    }
    if (given.metaType() != QMetaType::fromType<QString>() && given.canConvert<QStringList>()) {
        const std::wstring all = (given.toStringList().join(QChar(0)) + QChar(0)).toStdWString();
        return RegSetKeyValueW(top, path.c_str(), value.c_str(), REG_MULTI_SZ, all.c_str(), DWORD((all.size() + 1) * sizeof(wchar_t)));
    }
    // One with variables in it, such as %SystemRoot%, stays that way.
    DWORD type = REG_SZ;
    RegGetValueW(top, path.c_str(), value.c_str(), RRF_RT_ANY | RRF_NOEXPAND, &type, nullptr, nullptr);
    const std::wstring text = given.toString().toStdWString();
    return RegSetKeyValueW(top, path.c_str(), value.c_str(), type == REG_EXPAND_SZ ? REG_EXPAND_SZ : REG_SZ, text.c_str(), DWORD((text.size() + 1) * sizeof(wchar_t)));
}

void registry::remove(const QString& key, const QString& name) {
    QString rest;
    if (const HKEY top = root(key, rest)) RegDeleteKeyValueW(top, rest.toStdWString().c_str(), name.toStdWString().c_str());
}

RegistryValue::~RegistryValue() {
    delete m_notifier;
    if (m_open) RegCloseKey(m_open);
    if (m_event) CloseHandle(m_event);
}

void RegistryValue::componentComplete() {
    m_complete = true;
    open();
}

void RegistryValue::setKey(const QString& key) {
    if (key == m_key) return;
    m_key = key;
    Q_EMIT keyChanged();
    if (m_complete) open();
}

void RegistryValue::setName(const QString& name) {
    if (name == m_name) return;
    m_name = name;
    Q_EMIT nameChanged();
    if (m_complete) read();
}

void RegistryValue::open() {
    if (m_open) RegCloseKey(std::exchange(m_open, nullptr));
    QString rest;
    const HKEY top = registry::root(m_key, rest);
    if (!top) return void(qmlWarning(this) << "A registry key starts with HKCU, HKLM or HKCR: " << m_key);
    if (!m_event) {
        m_event = CreateEventW(nullptr, false, false, nullptr);
        m_notifier = new QWinEventNotifier(m_event);
        connect(m_notifier, &QWinEventNotifier::activated, this, [this] {
            arm();
            read();
        });
    }
    if (!RegOpenKeyExW(top, rest.toStdWString().c_str(), 0, KEY_NOTIFY, &m_open)) arm();
    read();
}

void RegistryValue::arm() {
    if (m_open) RegNotifyChangeKeyValue(m_open, false, REG_NOTIFY_CHANGE_LAST_SET, m_event, true);
}

void RegistryValue::read() {
    const QVariant value = registry::read(m_key, m_name);
    if (value == m_value && value.isValid() == m_value.isValid()) return;
    m_value = value;
    Q_EMIT valueChanged();
}

void RegistryValue::setValue(const QVariant& value) {
    if (!m_complete) return void(qmlWarning(this) << "The value of a registry entry can only be set from code, not when the shell loads");
    if (!value.isValid()) return remove();
    if (const LSTATUS error = registry::write(m_key, m_name, value)) qmlWarning(this) << "Could not write " << m_key << ": " << qt_error_string(error);
    // The key may be new.
    if (!m_open) return open();
    read();
}

void RegistryValue::remove() {
    registry::remove(m_key, m_name);
    read();
}
