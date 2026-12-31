#include "engine.h"

#include <d3d11.h>
#include <dwrite_3.h>
#include <winhttp.h>
#include <wrl/client.h>

#include <QtNetwork/QNetworkProxyFactory>

namespace {
using CreateDevice = decltype(&D3D11CreateDevice);
CreateDevice s_createDevice;

// Every window has a device of its own, and drivers start about thirty threads for each. The windows have render
// threads already.
HRESULT WINAPI createDevice(IDXGIAdapter* adapter, D3D_DRIVER_TYPE type, HMODULE software, UINT flags, const D3D_FEATURE_LEVEL* levels,
                            UINT count, UINT sdk, ID3D11Device** device, D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** context) {
    return s_createDevice(adapter, type, software, flags | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS, levels, count, sdk, device, level, context);
}

template <class T> T swap(T* slot, T value) {
    DWORD before;
    if (!VirtualProtect(slot, sizeof(T), PAGE_READWRITE, &before)) return nullptr;
    const T old = *slot;
    *slot = value;
    VirtualProtect(slot, sizeof(T), before, &before);
    return old;
}

/// Where `module` keeps the address of a function of another library.
void** imported(HMODULE module, const char* library, const char* function) {
    const auto base = reinterpret_cast<BYTE*>(module);
    const auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const DWORD table = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!table) return nullptr;
    for (auto entry = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + table); entry->Name; ++entry) {
        if (_stricmp(reinterpret_cast<char*>(base + entry->Name), library) || !entry->OriginalFirstThunk) continue;
        const auto names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + entry->OriginalFirstThunk);
        const auto slots = reinterpret_cast<void**>(base + entry->FirstThunk);
        for (int i = 0; names[i].u1.AddressOfData; ++i) {
            if (IMAGE_SNAP_BY_ORDINAL(names[i].u1.Ordinal)) continue;
            if (!strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData)->Name, function)) return slots + i;
        }
    }
    return nullptr;
}

using CreateReference = HRESULT(STDMETHODCALLTYPE*)(IDWriteFactory*, const void*, UINT32, IDWriteFontFileLoader*, IDWriteFontFile**);
constexpr int CreateReferenceSlot = 8;
CreateReference s_createReference;
thread_local const wchar_t* s_file;

HRESULT STDMETHODCALLTYPE createReference(IDWriteFactory* factory, const void* key, UINT32 size, IDWriteFontFileLoader* loader, IDWriteFontFile** out) {
    if (s_file) return factory->CreateFontFileReference(s_file, nullptr, out);
    return s_createReference(factory, key, size, loader, out);
}

// With automatic detection on, as it is by default, Windows searches the network for a proxy while the main thread
// waits. Right after signing in there may be no network yet, and then it takes seconds.
class Proxies : public QNetworkProxyFactory {
    QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery& query) override {
        WINHTTP_CURRENT_USER_IE_PROXY_CONFIG set{};
        WinHttpGetIEProxyConfigForCurrentUser(&set);
        // shortcut: a proxy that only the network tells of isn't used, that needs the search in another thread.
        const bool known = set.lpszAutoConfigUrl || set.lpszProxy;
        for (const LPWSTR text : {set.lpszAutoConfigUrl, set.lpszProxy, set.lpszProxyBypass}) GlobalFree(text);
        return known ? systemProxyForQuery(query) : QList{QNetworkProxy(QNetworkProxy::NoProxy)};
    }
};
}

void engine::slim() {
    const auto slot = reinterpret_cast<CreateDevice*>(imported(GetModuleHandleW(L"Qt6Gui.dll"), "d3d11.dll", "D3D11CreateDevice"));
    if (!slot) return;
    s_createDevice = *slot;
    swap(slot, &createDevice);
}

void engine::hurry() {
    QNetworkProxyFactory::setApplicationProxyFactory(new Proxies);
    // Loading the graphics driver takes a tenth of a second. The windows find it there.
    std::thread([] {
        Microsoft::WRL::ComPtr<ID3D11Device> device;
        D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr);
        Sleep(5000);
    }).detach();
}

// Qt keeps fonts in memory and copies the whole file for every size and style in use. A font DirectWrite opens
// itself is shared, so it gets the file in place of the data Qt has.
int engine::addFont(const QString& file) {
    const QString path = QDir::toNativeSeparators(file);
    Microsoft::WRL::ComPtr<IDWriteFactory> factory;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory6), &factory))) return QFontDatabase::addApplicationFont(file);
    const auto slot = *reinterpret_cast<CreateReference**>(factory.Get()) + CreateReferenceSlot;
    s_createReference = *slot;
    s_file = reinterpret_cast<const wchar_t*>(path.utf16());
    swap(slot, &createReference);
    // Only has to differ from font to font.
    const int id = QFontDatabase::addApplicationFontFromData(path.toUtf8());
    swap(slot, s_createReference);
    s_file = nullptr;
    return id < 0 ? QFontDatabase::addApplicationFont(file) : id;
}
