#include "capture.h"

#include <d3d11_4.h>
#include <rhi/qrhi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Graphics.DirectX.h>

#include "screens.h"
#include "toplevels.h"

using namespace winrt::Windows::Graphics::Capture;
using namespace winrt::Windows::Graphics::DirectX;

/// Used by the thread that draws the window.
struct CaptureSession {
    HWND window = nullptr;
    HMONITOR monitor = nullptr;
    bool cursor = false;
    GraphicsCaptureItem item{nullptr};
    Direct3D11::IDirect3DDevice device{nullptr};
    winrt::com_ptr<ID3D11DeviceContext> context;
    Direct3D11CaptureFramePool pool{nullptr};
    GraphicsCaptureSession session{nullptr};
    winrt::Windows::Graphics::SizeInt32 poolSize{};
    /// Frames arrive on any thread.
    QMutex guard;
    ScreencopyView* view = nullptr;
    bool failed = false;

    ~CaptureSession() { close(); }
    void close() {
        try {
            if (session) session.Close();
            if (pool) pool.Close();
        } catch (const winrt::hresult_error&) {
        }
        session = nullptr;
        pool = nullptr;
    }
    bool open(QQuickWindow* on, const std::shared_ptr<CaptureSession>& self);
};

bool CaptureSession::open(QQuickWindow* on, const std::shared_ptr<CaptureSession>& self) {
    if (session || failed) return !failed;
    failed = true;
    auto* renderer = on->rendererInterface();
    if (renderer->graphicsApi() != QSGRendererInterface::Direct3D11) return qWarning() << "ScreencopyView needs Direct3D 11", false;
    try {
        winrt::com_ptr<ID3D11Device> d3d;
        d3d.copy_from(static_cast<ID3D11Device*>(renderer->getResource(on, QSGRendererInterface::DeviceResource)));
        d3d->GetImmediateContext(context.put());
        // Windows copies the frames on a thread of its own, with the same device.
        if (const auto shared = d3d.try_as<ID3D11Multithread>()) shared->SetMultithreadProtected(true);
        winrt::com_ptr<IInspectable> wrapped;
        winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(d3d.as<IDXGIDevice>().get(), wrapped.put()));
        device = wrapped.as<Direct3D11::IDirect3DDevice>();

        const auto maker = winrt::get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        winrt::check_hresult(window ? maker->CreateForWindow(window, winrt::guid_of<GraphicsCaptureItem>(), winrt::put_abi(item)) : maker->CreateForMonitor(monitor, winrt::guid_of<GraphicsCaptureItem>(), winrt::put_abi(item)));
        poolSize = item.Size();
        pool = Direct3D11CaptureFramePool::CreateFreeThreaded(device, DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, poolSize);
        pool.FrameArrived([weak = std::weak_ptr(self)](auto&&...) {
            const auto one = weak.lock();
            if (!one) return;
            const QMutexLocker lock(&one->guard);
            if (ScreencopyView* view = one->view) queue(view, [view] { view->update(); });
        });
        session = pool.CreateCaptureSession(item);
        session.IsCursorCaptureEnabled(cursor);
        try {
            session.IsBorderRequired(false);
        } catch (const winrt::hresult_error&) {
            // Windows 10 always draws its yellow border.
        }
        session.StartCapture();
        failed = false;
    } catch (const winrt::hresult_error& error) {
        // The window has closed, or isn't one that can be captured.
        qDebug().noquote() << "ScreencopyView:" << QString::fromWCharArray(error.message().c_str());
        close();
    }
    return !failed;
}

/// Keeps a copy of the last frame, with smaller versions of it for thumbnails.
class CaptureTexture : public QSGTexture {
public:
    ~CaptureTexture() override { delete m_texture; }
    qint64 comparisonKey() const override { return qint64(m_texture); }
    QRhiTexture* rhiTexture() const override { return m_texture; }
    QSize textureSize() const override { return m_texture ? m_texture->pixelSize() : QSize(); }
    bool hasAlphaChannel() const override { return true; }
    bool hasMipmaps() const override { return true; }
    void commitTextureOperations(QRhi*, QRhiResourceUpdateBatch* updates) override {
        if (std::exchange(m_changed, false)) updates->generateMips(m_texture);
    }
    bool copy(QRhi* rhi, ID3D11DeviceContext* context, ID3D11Texture2D* from, const QSize& size) {
        if (!m_texture || m_texture->pixelSize() != size) {
            delete m_texture;
            m_texture = rhi->newTexture(QRhiTexture::BGRA8, size, 1, QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips);
            if (!m_texture->create()) return false;
        }
        const D3D11_BOX box{0, 0, 0, UINT(size.width()), UINT(size.height()), 1};
        context->CopySubresourceRegion(reinterpret_cast<ID3D11Texture2D*>(m_texture->nativeTexture().object), 0, 0, 0, 0, from, 0, &box);
        m_changed = true;
        return true;
    }

private:
    QRhiTexture* m_texture = nullptr;
    bool m_changed = false;
};

class CaptureNode : public QSGNode {
public:
    explicit CaptureNode(QQuickWindow* window) : image(window->createImageNode()) {
        image->setFiltering(QSGTexture::Linear);
        image->setMipmapFiltering(QSGTexture::Linear);
        appendChildNode(image);
    }
    QSGImageNode* image;
    CaptureTexture texture;
    std::shared_ptr<CaptureSession> session;
};

ScreencopyView::ScreencopyView(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    connect(this, &ScreencopyView::paintCursorChanged, this, &ScreencopyView::restart);
}

ScreencopyView::~ScreencopyView() {
    stop();
}

void ScreencopyView::setSource(QObject* source) {
    if (source == m_source) return;
    if (m_source) m_source->disconnect(this);
    m_source = source;
    if (const auto* toplevel = qobject_cast<Toplevel*>(source)) {
        connect(toplevel, &Toplevel::closed, this, [this] {
            stop();
            Q_EMIT stopped();
        });
        // There is a picture again.
        connect(toplevel, &Toplevel::stateChanged, this, [this, toplevel] {
            if (!m_hasContent && !toplevel->minimized()) restart();
        });
    }
    if (std::exchange(m_hasContent, false)) Q_EMIT hasContentChanged();
    restart();
    Q_EMIT sourceChanged();
}

void ScreencopyView::setLive(bool live) {
    if (live == m_live) return;
    m_live = live;
    if (live && !m_session) restart();
    Q_EMIT liveChanged();
}

void ScreencopyView::setConstraint(const QSizeF& size) {
    if (size == m_constraint) return;
    m_constraint = size;
    sizes();
    Q_EMIT constraintSizeChanged();
}

void ScreencopyView::captureFrame() {
    restart();
}

void ScreencopyView::stop() {
    if (!m_session) return;
    {
        const QMutexLocker lock(&m_session->guard);
        m_session->view = nullptr;
    }
    m_session.reset();
    update();
}

void ScreencopyView::restart() {
    stop();
    const auto* toplevel = qobject_cast<Toplevel*>(m_source);
    const auto* screen = qobject_cast<ShellScreen*>(m_source);
    if (!toplevel && !screen) return;
    m_session = std::make_shared<CaptureSession>();
    if (toplevel) m_session->window = toplevel->hwnd();
    else m_session->monitor = screen->monitor();
    m_session->cursor = m_cursor;
    m_session->view = this;
    update();
}

void ScreencopyView::releaseResources() {
    stop();
}

void ScreencopyView::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    // Nobody pays for pictures that can't be seen.
    if (change == ItemVisibleHasChanged) data.boolValue ? restart() : stop();
    if (change == ItemSceneChange && data.window && isVisible()) restart();
}

void ScreencopyView::sizes() {
    if (m_size.isEmpty()) return;
    const QSizeF size = m_constraint.isEmpty() ? QSizeF(m_size) : QSizeF(m_size).scaled(m_constraint, Qt::KeepAspectRatio);
    setImplicitSize(size.width(), size.height());
}

QSGNode* ScreencopyView::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<CaptureNode*>(old);
    // The last picture stays, also of a window that has closed.
    if (!m_session || !m_session->open(window(), m_session)) {
        if (node) node->session.reset();
        if (node) node->image->setRect(boundingRect());
        return node;
    }
    QSize size;
    try {
        Direct3D11CaptureFrame frame{nullptr};
        while (const auto next = m_session->pool.TryGetNextFrame()) frame = next;
        if (frame) {
            const auto content = frame.ContentSize();
            const auto access = frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
            winrt::com_ptr<ID3D11Texture2D> from;
            winrt::check_hresult(access->GetInterface(IID_PPV_ARGS(from.put())));
            size = QSize(qMin(content.Width, m_session->poolSize.Width), qMin(content.Height, m_session->poolSize.Height));
            if (!node) node = new CaptureNode(window());
            node->session = m_session;
            if (size.isEmpty() || !node->texture.copy(window()->rhi(), m_session->context.get(), from.get(), size)) size = {};
            else {
                node->image->setTexture(&node->texture);
                node->image->setSourceRect(QRectF({}, size));
                node->image->markDirty(QSGNode::DirtyMaterial);
            }
            if (content.Width != m_session->poolSize.Width || content.Height != m_session->poolSize.Height) {
                m_session->poolSize = content;
                m_session->pool.Recreate(m_session->device, DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, content);
            }
        }
    } catch (const winrt::hresult_error& error) {
        qDebug().noquote() << "ScreencopyView:" << QString::fromWCharArray(error.message().c_str());
    }
    if (!node || !node->texture.rhiTexture()) {
        delete node;
        return nullptr;
    }
    node->image->setRect(boundingRect());
    if (!size.isEmpty() && (size != m_size || !m_hasContent || !m_live)) {
        queue(this, [this, size] {
            if (size != m_size) {
                m_size = size;
                sizes();
                Q_EMIT sourceSizeChanged();
            }
            if (!std::exchange(m_hasContent, true)) Q_EMIT hasContentChanged();
            if (!m_live) stop();
        });
    }
    return node;
}
