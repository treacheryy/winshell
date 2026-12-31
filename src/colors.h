#pragma once
#include "native.h"

/// The main colours of a picture.
class ColorQuantizer : public QObject {
    Q_OBJECT
    QML_ELEMENT
    /// A url or a path.
    Q_PROPERTY(QUrl source MEMBER m_source NOTIFY sourceChanged)
    /// Gives up to 2 to this power colours.
    Q_PROPERTY(qreal depth MEMBER m_depth NOTIFY depthChanged)
    Q_PROPERTY(int rescaleSize MEMBER m_side NOTIFY rescaleSizeChanged)
    /// The most common first.
    Q_PROPERTY(QList<QColor> colors READ colors NOTIFY colorsChanged)
    /// How many pixels each of them stands for.
    Q_PROPERTY(QList<int> counts MEMBER m_counts NOTIFY colorsChanged)
    /// From 0 for grey. A bright photo has 40 and more.
    Q_PROPERTY(qreal colorfulness MEMBER m_colorfulness NOTIFY colorsChanged)

public:
    explicit ColorQuantizer(QObject* parent = nullptr);
    QList<QColor> colors() const { return m_colors; }
    static QList<QColor> quantize(const QImage& image, int depth, QList<int>* counts = nullptr);
    static qreal colorfulness(const QImage& image);

Q_SIGNALS:
    void sourceChanged();
    void depthChanged();
    void rescaleSizeChanged();
    void colorsChanged();

private:
    void work();
    QUrl m_source;
    qreal m_depth = 3;
    int m_side = 64;
    QList<QColor> m_colors;
    QList<int> m_counts;
    qreal m_colorfulness = 0;
    QTimer m_later;
    int m_turn = 0;
};

/// The calmest part of a picture that fills a screen, for a clock on the wallpaper.
class CalmSpot : public QObject {
    Q_OBJECT
    QML_ELEMENT
    /// A url or a path.
    Q_PROPERTY(QUrl source MEMBER m_source NOTIFY changed)
    /// The picture is cropped to this size, as Image.PreserveAspectCrop does.
    Q_PROPERTY(QSize screenSize MEMBER m_screen NOTIFY changed)
    /// How much room is needed.
    Q_PROPERTY(QSize size MEMBER m_size NOTIFY changed)
    /// How far it stays away from the edges.
    Q_PROPERTY(int padding MEMBER m_padding NOTIFY changed)
    /// Looks for the opposite.
    Q_PROPERTY(bool busiest MEMBER m_busiest NOTIFY changed)
    /// The middle of the spot.
    Q_PROPERTY(QPointF center MEMBER m_center NOTIFY found)
    /// The colour there.
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY found)

public:
    explicit CalmSpot(QObject* parent = nullptr);
    static QRect find(const QImage& image, const QSize& size, int padding, bool busiest);

Q_SIGNALS:
    void changed();
    void found();

private:
    void work();
    QUrl m_source;
    QSize m_screen, m_size{300, 300};
    int m_padding = 0, m_turn = 0;
    bool m_busiest = false;
    QPointF m_center;
    QColor m_color;
    QTimer m_later;
};
