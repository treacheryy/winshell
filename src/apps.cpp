#include "apps.h"

#include <initguid.h>
#include <knownfolders.h>
#include <shlguid.h>
#include <propkey.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include "icons.h"
#include "shell.h"

using Microsoft::WRL::ComPtr;

QString iconUrl(const QString& given, const QStringList& alsoNamed) {
    if (given.startsWith(u"image:") || given.startsWith(u"data:") || given.startsWith(u"qrc:")) return given;
    const QString name = given.startsWith(u"file:") ? QUrl(given).toLocalFile() : given;
    const QString own = pictures::isPicture(name) && QFileInfo(name).isAbsolute() ? name : pictures::find(QStringList(name) + alsoNamed);
    if (own.isEmpty() && name.isEmpty()) return {};
    const QString address = QStringLiteral("image://icon/") + QString::fromLatin1(QUrl::toPercentEncoding(own.isEmpty() ? name : own));
    // The time makes it a new address once the file is another one.
    return own.isEmpty() ? address : address + QStringLiteral("?v=") + QString::number(QFileInfo(own).lastModified().toMSecsSinceEpoch(), 36);
}

QImage IconProvider::requestImage(const QString& given, QSize* size, const QSize& requestedSize) {
    // Internet shortcuts, such as games of Steam, have no icon in a multithreaded apartment.
    needCom(COINIT_APARTMENTTHREADED);
    const QString id = QUrl::fromPercentEncoding(given.section(u'?', 0, 0).toUtf8());
    const int side = qBound(16, qMax(requestedSize.width(), requestedSize.height()), 256);
    if (pictures::isPicture(id) && QFileInfo(id).isAbsolute()) {
        const QString color = QUrlQuery(given.section(u'?', 1)).queryItemValue(QStringLiteral("color"));
        const QImage image = pictures::load(id, qMax(side, requestedSize.width()), color.isEmpty() ? QColor(Qt::black) : QColor(u'#' + color));
        if (size) *size = image.size();
        return image;
    }
    // Some apps are called like an address, such as steam://rungameid/400.
    const bool file = (id.size() > 2 && id[1] == u':') || id.startsWith(u"\\\\");
    const QString name = file ? QDir::toNativeSeparators(id) : QStringLiteral("shell:AppsFolder\\") + id;
    ComPtr<IShellItemImageFactory> factory;
    HBITMAP bitmap = nullptr;
    QImage image;
    if (SUCCEEDED(SHCreateItemFromParsingName(reinterpret_cast<LPCWSTR>(name.utf16()), nullptr, IID_PPV_ARGS(&factory))) && SUCCEEDED(factory->GetImage({side, side}, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bitmap))) {
        BITMAP about{};
        GetObjectW(bitmap, sizeof about, &about);
        // Its alpha is not premultiplied.
        image = QImage(about.bmWidth, about.bmHeight, QImage::Format_ARGB32);
        BITMAPINFO info{.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = about.bmWidth, .biHeight = -about.bmHeight, .biPlanes = 1, .biBitCount = 32}};
        const HDC dc = GetDC(nullptr);
        GetDIBits(dc, bitmap, 0, UINT(about.bmHeight), image.bits(), &info, DIB_RGB_COLORS);
        ReleaseDC(nullptr, dc);
        DeleteObject(bitmap);
    } else if (SHSTOCKICONINFO info{.cbSize = sizeof info}; !file && SUCCEEDED(SHGetStockIconInfo(SIID_APPLICATION, SHGSI_ICON, &info))) {
        // What Windows shows for a program without an icon.
        image = iconImage(info.hIcon);
        DestroyIcon(info.hIcon);
    }
    if (size) *size = image.size();
    return image;
}

void DesktopEntry::execute() const {
    Global::instance()->open(QStringLiteral("shell:AppsFolder\\") + id);
}

void DesktopEntry::executeAsAdmin() const {
    Global::instance()->open(path.isEmpty() ? QStringLiteral("shell:AppsFolder\\") + id : path, {}, true);
}

static QList<FoundApp> scan() {
    needCom();
    QList<FoundApp> list;
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> items;
    if (FAILED(SHCreateItemFromParsingName(L"shell:AppsFolder", nullptr, IID_PPV_ARGS(&folder))) || FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items)))) return list;
    ComPtr<IShellItem2> item;
    const auto text = [&](const PROPERTYKEY& key) {
        LPWSTR value = nullptr;
        if (FAILED(item->GetString(key, &value))) return QString();
        const QString result = QString::fromWCharArray(value);
        CoTaskMemFree(value);
        return result;
    };
    for (ComPtr<IShellItem> next; items->Next(1, next.ReleaseAndGetAddressOf(), nullptr) == S_OK;) {
        if (FAILED(next.As(&item))) continue;
        FoundApp app{text(PKEY_AppUserModel_ID), text(PKEY_ItemNameDisplay), text(PKEY_Link_TargetParsingPath)};
        if (!app.id.isEmpty() && !app.name.isEmpty()) list.append(app);
    }
    std::sort(list.begin(), list.end(), [](const FoundApp& a, const FoundApp& b) { return a.name.localeAwareCompare(b.name) < 0; });
    return list;
}

DesktopEntries::DesktopEntries() {
    m_later.setSingleShot(true);
    m_later.setInterval(1500);
    connect(&m_later, &QTimer::timeout, this, &DesktopEntries::refresh);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_later, qOverload<>(&QTimer::start));
    for (const KNOWNFOLDERID& id : {FOLDERID_Programs, FOLDERID_CommonPrograms}) {
        PWSTR path = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path))) m_watcher.addPath(QString::fromWCharArray(path));
        CoTaskMemFree(path);
    }
    // Right after signing in Windows may not have its list together yet.
    connect(Native::instance(), &Native::taskbarCreated, &m_later, qOverload<>(&QTimer::start));
    m_first = std::async(std::launch::async, scan);
}

void DesktopEntries::finish() const {
    if (m_first.valid()) const_cast<DesktopEntries*>(this)->take(m_first.get());
}

void DesktopEntries::refresh() {
    QThreadPool::globalInstance()->start([this] {
        queue(this, [this, found = scan()] { take(found); });
    });
}

void DesktopEntries::take(const QList<FoundApp>& found) {
    QList<QObject*> next;
    for (const FoundApp& app : found) {
        DesktopEntry* entry = byId(app.id);
        if (!entry || entry->name != app.name) {
            entry = new DesktopEntry(this);
            entry->id = app.id;
            entry->name = app.name;
            entry->path = app.path;
        }
        next.append(entry);
    }
    const QList<QObject*> old = m_model.values();
    m_model.sync(next);
    for (QObject* o : old)
        if (!next.contains(o)) QTimer::singleShot(2000, o, &QObject::deleteLater);
    if (next != old) Q_EMIT applicationsChanged();
}

DesktopEntry* DesktopEntries::byId(const QString& id) const {
    finish();
    for (QObject* o : m_model.values())
        if (static_cast<DesktopEntry*>(o)->id.compare(id, Qt::CaseInsensitive) == 0) return static_cast<DesktopEntry*>(o);
    return nullptr;
}

DesktopEntry* DesktopEntries::heuristicLookup(const QString& name) const {
    if (name.isEmpty()) return nullptr;
    if (DesktopEntry* entry = byId(name)) return entry;
    const QString file = QFileInfo(name).completeBaseName();
    // Many entries open a folder with it.
    if (file.compare(u"explorer", Qt::CaseInsensitive) == 0) return byId(QStringLiteral("Microsoft.Windows.Explorer"));
    for (QObject* o : m_model.values()) {
        auto* entry = static_cast<DesktopEntry*>(o);
        if (entry->name.compare(name, Qt::CaseInsensitive) == 0 || (!entry->path.isEmpty() && (QDir::toNativeSeparators(name).compare(entry->path, Qt::CaseInsensitive) == 0 || QFileInfo(entry->path).completeBaseName().compare(file, Qt::CaseInsensitive) == 0))) return entry;
    }
    return nullptr;
}
