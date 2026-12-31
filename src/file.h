#pragma once
#include "native.h"

/// Properties of it, or of a type made from it, are an object in the file.
class JsonObject : public QObject {
    Q_OBJECT
    QML_ELEMENT
public:
    using QObject::QObject;
    QJsonObject save() const;
    /// Values that are missing stay as they are.
    void load(const QJsonObject& json);
    /// Calls `changed` whenever a property of it or of an object in it does.
    void watch(QObject* receiver, const QMetaMethod& changed);
};

/// The file of a FileView as properties.
class JsonAdapter : public JsonObject {
    Q_OBJECT
    QML_ELEMENT
public:
    using JsonObject::JsonObject;

Q_SIGNALS:
    void changed();
};

/// Why a FileView failed.
namespace FileViewError {
Q_NAMESPACE
QML_ELEMENT
enum Enum { Success, Unknown, FileNotFound };
Q_ENUM_NS(Enum)
}

/// Reads and writes a file.
class FileView : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_CLASSINFO("DefaultProperty", "adapter")
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(bool loaded READ isLoaded NOTIFY loadedChanged)
    /// Emits `fileChanged` when another program writes to it. Call reload() to take it in.
    Q_PROPERTY(bool watchChanges READ watchChanges WRITE setWatchChanges NOTIFY watchChangesChanged)
    Q_PROPERTY(bool atomicWrites MEMBER m_atomic NOTIFY atomicWritesChanged)
    // For scripts written for Quickshell. Files are always read and written right away.
    Q_PROPERTY(bool preload MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool blockLoading MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool blockAllReads MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool blockWrites MEMBER m_unused NOTIFY unusedChanged)
    Q_PROPERTY(bool printErrors MEMBER m_print NOTIFY printErrorsChanged)
    Q_PROPERTY(JsonAdapter* adapter READ adapter WRITE setAdapter NOTIFY adapterChanged)

public:
    explicit FileView(QObject* parent = nullptr);
    QString path() const { return m_path; }
    void setPath(const QString& path);
    bool isLoaded() const { return m_loaded; }
    bool watchChanges() const { return m_watching; }
    void setWatchChanges(bool on);
    JsonAdapter* adapter() const { return m_adapter; }
    void setAdapter(JsonAdapter* adapter);
    void classBegin() override {}
    void componentComplete() override;

    Q_INVOKABLE QString text() const { return QString::fromUtf8(m_data); }
    Q_INVOKABLE QByteArray data() const { return m_data; }
    Q_INVOKABLE void reload();
    Q_INVOKABLE void setText(const QString& text) { write(text.toUtf8()); }
    Q_INVOKABLE void setData(const QByteArray& data) { write(data); }
    Q_INVOKABLE void writeAdapter();

Q_SIGNALS:
    void loaded();
    void loadFailed(FileViewError::Enum error);
    void saved();
    void saveFailed(FileViewError::Enum error);
    /// Someone else changed the file.
    void fileChanged();
    /// A property of the adapter changed.
    void adapterUpdated();
    void textChanged();
    void pathChanged();
    void loadedChanged();
    void watchChangesChanged();
    void atomicWritesChanged();
    void printErrorsChanged();
    void unusedChanged();
    void adapterChanged();

private:
    void write(const QByteArray& data);
    void watch();
    QString m_path;
    QByteArray m_data;
    QFileSystemWatcher m_watcher;
    QPointer<JsonAdapter> m_adapter;
    bool m_loaded = false, m_watching = false, m_atomic = true, m_print = true, m_complete = false, m_filling = false, m_unused = false;
};

/// Questions about files, and small things done with them. Takes paths and file urls.
class Files : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Files)

public:
    Q_INVOKABLE bool exists(const QString& path) const;
    Q_INVOKABLE bool isFolder(const QString& path) const;
    /// Names of the files in a folder, such as those that fit "*.json".
    Q_INVOKABLE QStringList list(const QString& folder, const QString& pattern = QStringLiteral("*")) const;
    /// Makes a folder, with those above it.
    Q_INVOKABLE bool makeFolder(const QString& path) const;
    /// Deletes one file.
    Q_INVOKABLE bool remove(const QString& file) const;
    /// Such as "image/png", from what is in the file.
    Q_INVOKABLE QString mimeType(const QString& file) const;
    Q_INVOKABLE QString base64(const QString& file) const;
    /// Width and height of a picture without loading it.
    Q_INVOKABLE QSize imageSize(const QString& file) const;
};

/// A value in the registry, such as key "HKCU/Control Panel/Desktop" and name "WallPaper". It follows changes from outside.
class RegistryValue : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_PROPERTY(QString key READ key WRITE setKey NOTIFY keyChanged)
    /// Empty is the default value of the key.
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    /// Undefined when it doesn't exist. Writing a whole number makes a DWORD, text a string.
    Q_PROPERTY(QVariant value READ value WRITE setValue NOTIFY valueChanged)

public:
    using QObject::QObject;
    ~RegistryValue() override;
    QString key() const { return m_key; }
    void setKey(const QString& key);
    QString name() const { return m_name; }
    void setName(const QString& name);
    QVariant value() const { return m_value; }
    void setValue(const QVariant& value);
    /// Deletes the value.
    Q_INVOKABLE void remove();
    void classBegin() override {}
    void componentComplete() override;

Q_SIGNALS:
    void keyChanged();
    void nameChanged();
    void valueChanged();

private:
    void open();
    void read();
    void arm();
    QString m_key, m_name;
    QVariant m_value;
    HKEY m_open = nullptr;
    HANDLE m_event = nullptr;
    QWinEventNotifier* m_notifier = nullptr;
    bool m_complete = false;
};

namespace registry {
/// Takes HKCU, HKLM and HKCR in front.
HKEY root(const QString& path, QString& rest);
QVariant read(const QString& key, const QString& name);
LSTATUS write(const QString& key, const QString& name, const QVariant& value);
void remove(const QString& key, const QString& name);
}
