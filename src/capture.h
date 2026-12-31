#pragma once
#include "native.h"

struct CaptureSession;

/// A live picture of a window or a screen.
class ScreencopyView : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    /// A Toplevel or a ShellScreen.
    Q_PROPERTY(QObject* captureSource READ source WRITE setSource NOTIFY sourceChanged)
    /// Only one picture while it's off.
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY liveChanged)
    Q_PROPERTY(bool paintCursor MEMBER m_cursor NOTIFY paintCursorChanged)
    /// Windows gives none of a minimized window.
    Q_PROPERTY(bool hasContent READ hasContent NOTIFY hasContentChanged)
    Q_PROPERTY(QSize sourceSize READ sourceSize NOTIFY sourceSizeChanged)
    /// The implicit size keeps the shape of the source within this.
    Q_PROPERTY(QSizeF constraintSize READ constraint WRITE setConstraint NOTIFY constraintSizeChanged)

public:
    explicit ScreencopyView(QQuickItem* parent = nullptr);
    ~ScreencopyView() override;
    QObject* source() const { return m_source; }
    void setSource(QObject* source);
    bool live() const { return m_live; }
    void setLive(bool live);
    bool hasContent() const { return m_hasContent; }
    QSize sourceSize() const { return m_size; }
    QSizeF constraint() const { return m_constraint; }
    void setConstraint(const QSizeF& size);
    /// Another picture while `live` is off.
    Q_INVOKABLE void captureFrame();

Q_SIGNALS:
    void sourceChanged();
    void liveChanged();
    void paintCursorChanged();
    void hasContentChanged();
    void sourceSizeChanged();
    void constraintSizeChanged();
    void stopped();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;
    void releaseResources() override;

private:
    void restart();
    void stop();
    void sizes();
    QPointer<QObject> m_source;
    bool m_live = false, m_cursor = false, m_hasContent = false;
    QSize m_size;
    QSizeF m_constraint;
    std::shared_ptr<CaptureSession> m_session;
};
