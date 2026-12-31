#include "colors.h"

/// A path of Windows looks like a url whose scheme is the drive.
static QString localPath(const QUrl& url) {
    return url.isLocalFile() ? url.toLocalFile() : url.isRelative() || url.scheme().size() == 1 ? QUrl::fromPercentEncoding(url.toEncoded()) : QString();
}

ColorQuantizer::ColorQuantizer(QObject* parent) : QObject(parent) {
    m_later.setSingleShot(true);
    connect(&m_later, &QTimer::timeout, this, &ColorQuantizer::work);
    for (const auto signal : {&ColorQuantizer::sourceChanged, &ColorQuantizer::depthChanged, &ColorQuantizer::rescaleSizeChanged}) connect(this, signal, &m_later, qOverload<>(&QTimer::start));
}

/// Cuts the box of all colours in half along its longest side, and those again. The middle of each is a colour.
QList<QColor> ColorQuantizer::quantize(const QImage& image, int depth, QList<int>* counts) {
    QList<QRgb> pixels;
    for (int y = 0; y < image.height(); y++)
        for (int x = 0; x < image.width(); x++)
            if (const QRgb pixel = image.pixel(x, y); qAlpha(pixel) > 127) pixels.append(pixel);
    QList<QPair<QColor, qsizetype>> found;
    const auto channel = [](QRgb pixel, int c) { return int(pixel >> (8 * c) & 255); };
    const auto cut = [&](const auto& self, qsizetype from, qsizetype to, int left) -> void {
        if (from == to) return;
        int widest = 0, span = -1;
        qint64 sum[3]{};
        for (int c = 0; c < 3; c++) {
            int low = 255, high = 0;
            for (qsizetype i = from; i < to; i++) {
                const int value = channel(pixels[i], c);
                low = qMin(low, value);
                high = qMax(high, value);
                sum[c] += value;
            }
            if (high - low > span) {
                span = high - low;
                widest = c;
            }
        }
        const qsizetype count = to - from;
        if (!left || !span) return void(found.append({QColor(int(sum[2] / count), int(sum[1] / count), int(sum[0] / count)), count}));
        // At the mean, which keeps small spots of another colour apart.
        const int mean = int(sum[widest] / count);
        const auto middle = std::partition(pixels.begin() + from, pixels.begin() + to, [&](QRgb pixel) { return channel(pixel, widest) <= mean; }) - pixels.begin();
        self(self, from, middle, left - 1);
        self(self, middle, to, left - 1);
    };
    cut(cut, 0, pixels.size(), qBound(0, depth, 8));
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    QList<QColor> colors;
    for (const auto& [color, count] : std::as_const(found)) {
        colors.append(color);
        if (counts) counts->append(int(count));
    }
    return colors;
}

/// By Hasler and Suesstrunk, from how far apart red and green, and yellow and blue, are.
qreal ColorQuantizer::colorfulness(const QImage& image) {
    double sum[2]{}, squares[2]{};
    const double count = qMax(1.0, double(image.width()) * image.height());
    for (int y = 0; y < image.height(); y++) {
        for (int x = 0; x < image.width(); x++) {
            const QRgb p = image.pixel(x, y);
            const double apart[]{double(qRed(p) - qGreen(p)), (qRed(p) + qGreen(p)) / 2.0 - qBlue(p)};
            for (int i = 0; i < 2; i++) {
                sum[i] += apart[i];
                squares[i] += apart[i] * apart[i];
            }
        }
    }
    const double mean[]{sum[0] / count, sum[1] / count};
    const double spread = squares[0] / count - mean[0] * mean[0] + squares[1] / count - mean[1] * mean[1];
    return std::sqrt(qMax(0.0, spread)) + 0.3 * std::hypot(mean[0], mean[1]);
}

void ColorQuantizer::work() {
    const QString path = localPath(m_source);
    const int turn = ++m_turn;
    if (path.isEmpty()) return;
    QThreadPool::globalInstance()->start([self = QPointer(this), path, turn, side = m_side, depth = int(m_depth)] {
        QImageReader reader(path);
        reader.setDecideFormatFromContent(true);
        if (const QSize size = reader.size(); size.isValid() && side > 0) reader.setScaledSize(size.scaled(side, side, Qt::KeepAspectRatio).expandedTo({1, 1}));
        const QImage image = reader.read().convertToFormat(QImage::Format_ARGB32);
        QList<int> counts;
        const QList<QColor> colors = quantize(image, depth, &counts);
        QMetaObject::invokeMethod(qApp, [self, path, turn, colors, counts, colorful = colorfulness(image)] {
            if (!self || turn != self->m_turn) return;
            if (colors.isEmpty()) qWarning().noquote() << "ColorQuantizer can't read" << path;
            self->m_colors = colors;
            self->m_counts = counts;
            self->m_colorfulness = colorful;
            Q_EMIT self->colorsChanged();
        });
    });
}

// CalmSpot

CalmSpot::CalmSpot(QObject* parent) : QObject(parent) {
    m_later.setSingleShot(true);
    connect(&m_later, &QTimer::timeout, this, &CalmSpot::work);
    connect(this, &CalmSpot::changed, &m_later, qOverload<>(&QTimer::start));
}

/// Where the brightness of the pixels differs least from their mean.
QRect CalmSpot::find(const QImage& given, const QSize& size, int padding, bool busiest) {
    const QImage image = given.convertToFormat(QImage::Format_Grayscale8);
    const int w = image.width(), h = image.height();
    const QRect inside = QRect(0, 0, w, h).adjusted(padding, padding, -padding, -padding);
    const QSize room = size.boundedTo(inside.size());
    if (room.isEmpty()) return QRect(0, 0, w, h);
    // Sums of everything above and to the left of a pixel give the sum of any rectangle from its corners.
    std::vector<double> sums(size_t(w + 1) * (h + 1)), squares(sums.size());
    const auto at = [&](int x, int y) { return size_t(y) * (w + 1) + x; };
    for (int y = 0; y < h; y++) {
        const uchar* line = image.constScanLine(y);
        double sum = 0, square = 0;
        for (int x = 0; x < w; x++) {
            sum += line[x];
            square += double(line[x]) * line[x];
            sums[at(x + 1, y + 1)] = sums[at(x + 1, y)] + sum;
            squares[at(x + 1, y + 1)] = squares[at(x + 1, y)] + square;
        }
    }
    const double area = double(room.width()) * room.height();
    const auto over = [&](const std::vector<double>& of, int x, int y) { return (of[at(x + room.width(), y + room.height())] - of[at(x, y + room.height())] - of[at(x + room.width(), y)] + of[at(x, y)]) / area; };
    QRect best(inside.topLeft(), room);
    double least = std::numeric_limits<double>::max();
    for (int y = inside.top(); y + room.height() <= inside.bottom() + 1; y++) {
        for (int x = inside.left(); x + room.width() <= inside.right() + 1; x++) {
            const double mean = over(sums, x, y), spread = (over(squares, x, y) - mean * mean) * (busiest ? -1 : 1);
            if (spread >= least) continue;
            least = spread;
            best.moveTopLeft({x, y});
        }
    }
    return best;
}

void CalmSpot::work() {
    const QString path = localPath(m_source);
    const int turn = ++m_turn;
    if (path.isEmpty() || m_screen.isEmpty()) return;
    QThreadPool::globalInstance()->start([self = QPointer(this), path, turn, screen = m_screen, size = m_size, padding = m_padding, busiest = m_busiest] {
        // A quarter of the size is close enough and sixteen times less work.
        const auto quarter = [](const QSize& s) { return (s / 4).expandedTo({1, 1}); };
        QImageReader reader(path);
        reader.setDecideFormatFromContent(true);
        const QSize shown = quarter(screen), full = reader.size().scaled(shown, Qt::KeepAspectRatioByExpanding);
        reader.setScaledSize(full);
        const QImage image = reader.read().copy(QRect(QPoint((full.width() - shown.width()) / 2, (full.height() - shown.height()) / 2), shown));
        if (image.isNull()) return;
        const QRect spot = find(image, quarter(size), padding / 4, busiest);
        const QList<QColor> colors = ColorQuantizer::quantize(image.copy(spot).convertToFormat(QImage::Format_ARGB32), 2);
        QMetaObject::invokeMethod(qApp, [self, turn, center = QRectF(spot).center() * 4, color = colors.value(0)] {
            if (!self || turn != self->m_turn) return;
            self->m_center = center;
            self->m_color = color;
            Q_EMIT self->found();
        });
    });
}
