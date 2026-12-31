#include "icons.h"

#include <QPainter>
#include <QSvgRenderer>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include "file.h"
#include "shell.h"

using Microsoft::WRL::ComPtr;

// Pictures

bool pictures::isPicture(const QString& file) {
    static const QStringList known{"svg", "png", "ico", "cur", "jpg", "jpeg", "webp", "gif", "bmp"};
    return known.contains(QFileInfo(file).suffix().toLower());
}

static QHash<QString, QString> own, drawn;
static bool looked = false;

void pictures::forget() {
    own.clear();
    drawn.clear();
    looked = false;
}

QString pictures::find(const QStringList& names, const QString& symbol) {
    if (const QString shell = Shell::instance()->folder(); !shell.isEmpty() && !std::exchange(looked, true)) {
        QStringList files;
        for (QDirIterator it(shell + QStringLiteral("/icons"), QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
            if (const QString file = it.next(); isPicture(file)) files.append(file);
        // Those at the top win over whole packs in folders below.
        std::sort(files.begin(), files.end(), [](const QString& a, const QString& b) { return std::pair(a.count(u'/'), a) < std::pair(b.count(u'/'), b); });
        for (const QString& file : std::as_const(files)) {
            auto& map = file.contains(u"/symbols/", Qt::CaseInsensitive) ? drawn : own;
            if (const QString name = QFileInfo(file).completeBaseName().toLower(); !map.contains(name)) map.insert(name, file);
        }
    }
    for (const QString& given : names) {
        const QString name = given.toLower();
        const bool path = name.contains(u'\\') || name.contains(u'/');
        QStringList parts{path ? QFileInfo(QDir::fromNativeSeparators(name)).completeBaseName() : name};
        // Vendor.Product_hash!App, or com.vendor.Product
        if (!path) parts << name.section(u'!', 1) << name.section(u'!', 0, 0).section(u'_', 0, 0).section(u'.', -1);
        for (const QString& part : std::as_const(parts))
            if (const auto at = own.constFind(part); !part.isEmpty() && at != own.cend()) return *at;
    }
    return drawn.value(symbol.toLower());
}

QImage pictures::load(const QString& file, int side, const QColor& ink) {
    if (file.endsWith(u".svg", Qt::CaseInsensitive)) {
        QFile source(file);
        if (!source.open(QIODevice::ReadOnly)) return {};
        QSvgRenderer renderer(source.readAll().replace("currentColor", ink.name().toLatin1()));
        if (!renderer.isValid()) return {};
        renderer.setAspectRatioMode(Qt::KeepAspectRatio);
        QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setOpacity(ink.alphaF());
        renderer.render(&painter);
        return image;
    }
    QImageReader reader(file);
    reader.setDecideFormatFromContent(true);
    // An ico has the same picture in several sizes. The smallest that is large enough, or else the largest.
    QImage best;
    for (int i = 0; i < qMax(1, reader.imageCount()); i++) {
        if (i) reader.jumpToImage(i);
        const QImage next = reader.read();
        if (next.isNull()) continue;
        const bool enough = next.width() >= side;
        if (best.isNull() || (best.width() < side ? next.width() > best.width() : enough && next.width() < best.width())) best = next;
    }
    return best.width() > side || best.height() > side ? best.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation) : best;
}

bool pictures::convert(const QString& picture, const QString& to, const QPointF& hotspot) {
    const QString from = QFileInfo(picture).suffix().toLower();
    if (from == QFileInfo(to).suffix().toLower()) {
        QFile::remove(to);
        return QFile::copy(picture, to);
    }
    const bool cursor = to.endsWith(u".cur");
    QByteArray head, body;
    QDataStream list(&head, QIODevice::WriteOnly);
    list.setByteOrder(QDataStream::LittleEndian);
    const QList<int> sizes = cursor ? QList<int>{32, 48, 64, 96, 128} : QList<int>{16, 20, 24, 32, 40, 48, 64, 96, 128, 256};
    list << quint16(0) << quint16(cursor ? 2 : 1) << quint16(sizes.size());
    for (const int side : sizes) {
        const QImage drawn = load(picture, side);
        if (drawn.isNull()) return false;
        QImage image(side, side, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QPainter(&image).drawImage((side - drawn.width()) / 2, (side - drawn.height()) / 2, drawn);

        QByteArray data;
        if (side == 256) {
            QBuffer buffer(&data);
            image.save(&buffer, "PNG");
        } else {
            // From the bottom up, and then a mask that nothing looks at next to an alpha channel. Its height counts too.
            const int mask = (side + 31) / 32 * 4 * side;
            const BITMAPINFOHEADER about{.biSize = sizeof about, .biWidth = side, .biHeight = 2 * side, .biPlanes = 1, .biBitCount = 32, .biSizeImage = DWORD(4 * side * side + mask)};
            data.append(reinterpret_cast<const char*>(&about), sizeof about);
            for (int y = side - 1; y >= 0; y--) data.append(reinterpret_cast<const char*>(image.constScanLine(y)), 4 * side);
            data.append(mask, '\0');
        }
        list << quint8(side) << quint8(side) << quint8(0) << quint8(0);
        if (cursor) list << quint16(hotspot.x() * (side - 1) + 0.5) << quint16(hotspot.y() * (side - 1) + 0.5);
        else list << quint16(1) << quint16(32);
        list << quint32(data.size()) << quint32(6 + 16 * sizes.size() + body.size());
        body += data;
    }
    QSaveFile file(to);
    return file.open(QIODevice::WriteOnly) && file.write(head + body) == head.size() + body.size() && file.commit();
}

// Windows

namespace {
struct Place {
    QString key, value;
};
}

static const QString CURSORS = QStringLiteral("HKCU\\Control Panel\\Cursors");

static const QMap<QString, QList<Place>>& named() {
    static const auto all = [] {
        QMap<QString, QList<Place>> map;
        const auto item = [](const char* id) { return QStringLiteral("HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\CLSID\\{%1}\\DefaultIcon").arg(QLatin1StringView(id)); };
        const QString bin = item("645FF040-5081-101B-9F08-00AA002F954E");
        map["this pc"] = {{item("20D04FE0-3AEA-1069-A2D8-08002B30309D"), {}}};
        map["user files"] = {{item("59031a47-3f72-44a7-89c5-5595fe6b30ee"), {}}};
        map["network"] = {{item("F02C1A0D-BE21-4350-88B0-7367FC96EF3C"), {}}};
        map["control panel"] = {{item("5399E694-6CE5-4D6C-8FCE-1D8870FDCBA0"), {}}};
        // Explorer copies one of the two to the default value when the bin fills up or is emptied.
        map["recycle bin"] = {{bin, "empty"}, {bin, {}}};
        map["recycle bin full"] = {{bin, "full"}};
        for (const char* name : {"Arrow", "Help", "AppStarting", "Wait", "Crosshair", "IBeam", "NWPen", "No", "SizeNS", "SizeWE", "SizeNWSE", "SizeNESW", "SizeAll", "UpArrow", "Hand", "Pin", "Person"})
            map["cursor " + QString::fromLatin1(name).toLower()] = {{CURSORS, QString::fromLatin1(name)}};
        return map;
    }();
    return all;
}

/// Empty for shortcuts and folders, whose icon isn't in the registry.
static QList<Place> placesOf(const QString& target) {
    if (const auto at = named().constFind(target.toLower()); at != named().cend()) return *at;
    static const QRegularExpression drive(QStringLiteral("^([A-Za-z]):[\\\\/]?$"));
    if (const auto m = drive.match(target); m.hasMatch()) return {{QStringLiteral("HKCU\\Software\\Classes\\Applications\\Explorer.exe\\Drives\\%1\\DefaultIcon").arg(m.captured(1).toUpper()), {}}};
    if (target.startsWith(u'.') && !target.contains(u'\\') && !target.contains(u'/')) {
        QString type = registry::read(QStringLiteral("HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\%1\\UserChoice").arg(target), QStringLiteral("ProgId")).toString();
        if (type.isEmpty()) type = registry::read(QStringLiteral("HKCR\\") + target, {}).toString();
        return {{QStringLiteral("HKCU\\Software\\Classes\\%1\\DefaultIcon").arg(type.isEmpty() ? target : type), {}}};
    }
    return {};
}

/// QFileInfo::isDir is also true for a shortcut to a folder.
static bool isFolder(const QString& path) {
    const QFileInfo info(path);
    return info.isDir() && !info.isShortcut();
}

static ComPtr<IShellLinkW> shortcut(const QString& file) {
    needCom();
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> stored;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) || FAILED(link.As(&stored)) || FAILED(stored->Load(file.toStdWString().c_str(), STGM_READWRITE))) return nullptr;
    return link;
}

/// The icon of a shortcut or a folder as "file,index". Empty when it has none of its own.
static QString iconOf(const QString& target) {
    wchar_t path[MAX_PATH] = {};
    int index = 0;
    if (isFolder(target)) {
        SHFOLDERCUSTOMSETTINGS settings{.dwSize = sizeof settings, .dwMask = FCSM_ICONFILE, .pszIconFile = path, .cchIconFile = MAX_PATH};
        if (FAILED(SHGetSetFolderCustomSettings(&settings, target.toStdWString().c_str(), FCS_READ))) return {};
        index = settings.iIconIndex;
    } else if (const auto link = shortcut(target)) {
        link->GetIconLocation(path, MAX_PATH, &index);
    }
    return *path ? QStringLiteral("%1,%2").arg(QString::fromWCharArray(path)).arg(index) : QString();
}

static bool putIcon(const QString& target, const QString& icon) {
    std::wstring file = icon.section(u',', 0, -2).toStdWString();
    const int index = icon.section(u',', -1).toInt();
    const std::wstring path = target.toStdWString();
    HRESULT result = E_FAIL;
    if (isFolder(target)) {
        SHFOLDERCUSTOMSETTINGS settings{.dwSize = sizeof settings, .dwMask = FCSM_ICONFILE, .pszIconFile = file.empty() ? nullptr : file.data(), .iIconIndex = index};
        result = SHGetSetFolderCustomSettings(&settings, path.c_str(), FCS_FORCEWRITE);
    } else if (const auto link = shortcut(target)) {
        ComPtr<IPersistFile> stored;
        result = link->SetIconLocation(file.c_str(), index);
        if (SUCCEEDED(result) && SUCCEEDED(result = link.As(&stored))) result = stored->Save(nullptr, true);
    }
    SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, path.c_str(), nullptr);
    return SUCCEEDED(result);
}

static QString storage() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/winshell/icons/");
}

WindowsIcons::WindowsIcons() {
    QFile file(storage() + QStringLiteral("changed.json"));
    if (file.open(QIODevice::ReadOnly)) m_state = QJsonDocument::fromJson(file.readAll()).object();
}

void WindowsIcons::save() {
    QSaveFile file(storage() + QStringLiteral("changed.json"));
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(m_state).toJson()) < 0 || !file.commit()) qWarning() << "Could not write down which icons were changed";
    Q_EMIT changedChanged();
}

QVariantMap WindowsIcons::changed() const {
    QVariantMap map;
    for (auto it = m_state.begin(); it != m_state.end(); ++it) map.insert(it.key(), it->toObject()["picture"].toString());
    return map;
}

QStringList WindowsIcons::names() const {
    return named().keys();
}

/// Tells Explorer, or the pointer, that there's something new.
static void announce(const QList<Place>& places) {
    if (places.isEmpty()) return;
    if (places[0].key == CURSORS) SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, SPIF_SENDCHANGE);
    else SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSHNOWAIT, nullptr, nullptr);
}

bool WindowsIcons::set(const QString& given, const QString& givenPicture, const QPointF& hotspot) {
    const QList<Place> places = placesOf(given);
    const QString target = places.isEmpty() ? QDir::toNativeSeparators(QFileInfo(given).absoluteFilePath()) : given.toLower();
    const QString picture = givenPicture.startsWith(u"file:") ? QUrl(givenPicture).toLocalFile() : givenPicture;
    if (places.isEmpty() && !isFolder(target) && !target.endsWith(u".lnk", Qt::CaseInsensitive)) return qWarning().noquote() << "Nothing that has an icon to change:" << given, false;

    // A copy, so the picture can move or go away. Explorer remembers icons by their path, so each gets its own.
    const bool cursor = target.startsWith(u"cursor ");
    const QString type = picture.endsWith(u".ani", Qt::CaseInsensitive) ? QStringLiteral(".ani") : cursor ? QStringLiteral(".cur") : QStringLiteral(".ico");
    const QByteArray hash = QCryptographicHash::hash((target + picture + QFileInfo(picture).lastModified().toString(Qt::ISODateWithMs)).toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
    QDir().mkpath(storage());
    const QString icon = QDir::toNativeSeparators(storage() + QString::fromLatin1(hash) + type);
    if (!pictures::convert(picture, icon, hotspot)) return qWarning().noquote() << "Not a picture:" << picture, false;

    // The first time counts, what comes after is ours.
    QJsonObject entry = m_state[target].toObject();
    if (entry.isEmpty()) {
        QJsonArray before;
        for (const Place& place : places) {
            const QVariant value = registry::read(place.key, place.value);
            before.append(QJsonObject{{"key", place.key}, {"value", place.value}, {"data", value.isValid() ? QJsonValue(value.toString()) : QJsonValue()}});
        }
        if (places.isEmpty()) before.append(iconOf(target));
        entry["before"] = before;
    }
    bool ok = places.isEmpty() ? putIcon(target, icon + QStringLiteral(",0")) : true;
    for (const Place& place : places) ok = !registry::write(place.key, place.value, cursor ? icon : icon + QStringLiteral(",0")) && ok;
    announce(places);
    if (!ok) {
        QFile::remove(icon);
        return qWarning().noquote() << "Could not change the icon of" << given, false;
    }
    const QString old = entry["icon"].toString();
    entry["picture"] = picture;
    entry["icon"] = icon;
    m_state[target] = entry;
    if (!old.isEmpty() && old != icon) QFile::remove(old);
    save();
    return true;
}

bool WindowsIcons::reset(const QString& given) {
    const QString target = m_state.contains(given.toLower()) ? given.toLower() : QDir::toNativeSeparators(QFileInfo(given).absoluteFilePath());
    if (!m_state.contains(target)) return false;
    const QJsonObject entry = m_state[target].toObject();
    bool ok = true;
    QList<Place> places;
    for (const QJsonValue& before : entry["before"].toArray()) {
        if (before.isString()) {
            // A shortcut or folder that is gone needs nothing.
            ok = !QFile::exists(target) || putIcon(target, before.toString());
            continue;
        }
        const Place place{before["key"].toString(), before["value"].toString()};
        places.append(place);
        if (before["data"].isString()) ok = !registry::write(place.key, place.value, before["data"].toString()) && ok;
        else registry::remove(place.key, place.value);
    }
    announce(places);
    QFile::remove(entry["icon"].toString());
    m_state.remove(target);
    save();
    return ok;
}

void WindowsIcons::resetAll() {
    for (const QString& target : m_state.keys()) reset(target);
}
