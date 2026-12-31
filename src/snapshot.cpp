#include "snapshot.h"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Storage.Streams.h>

using namespace winrt::Windows::Graphics::Imaging;
using winrt::Windows::Media::Ocr::OcrEngine;

Snapshot::Snapshot() = default;

static QString local(const QString& path) {
    return path.startsWith(u"file:") ? QUrl(path).toLocalFile() : path;
}

static QImage part(const QString& picture, const QRect& area) {
    QImage image(local(picture));
    if (image.isNull()) qWarning().noquote() << "Can't read the picture" << picture;
    return area.isEmpty() ? image : image.copy(area & image.rect());
}

/// PNG, unless the name says something else.
static bool store(const QImage& image, const QString& file) {
    const QString path = local(file);
    QDir().mkpath(QFileInfo(path).absolutePath());
    const QByteArray type = QFileInfo(path).suffix().toLower().toLatin1();
    if (image.save(path, QImageWriter::supportedImageFormats().contains(type) ? type.constData() : "png")) return true;
    return qWarning().noquote() << "Can't save a picture as" << path, false;
}

bool Snapshot::save(ShellScreen* screen, const QString& file) const {
    return screen && screen->handle() && store(screen->handle()->grabWindow(0).toImage(), file);
}

bool Snapshot::crop(const QString& picture, const QRect& area, const QString& file) const {
    const QImage image = part(picture, area);
    if (image.isNull()) return false;
    if (file.isEmpty()) return QGuiApplication::clipboard()->setImage(image), true;
    return store(image, file);
}

bool Snapshot::paste(const QString& file) const {
    const QImage image = QGuiApplication::clipboard()->image();
    return !image.isNull() && store(image, file);
}

QColor Snapshot::colorAt(qreal x, qreal y) const {
    QScreen* screen = QGuiApplication::screenAt(QPoint(int(x), int(y)));
    if (!screen) return {};
    const QPoint at = QPoint(int(x), int(y)) - screen->geometry().topLeft();
    return screen->grabWindow(0, at.x(), at.y(), 1, 1).toImage().pixelColor(0, 0);
}

QString TextReader::text() const {
    QStringList all;
    for (const QVariant& line : m_lines) all.append(line.toMap().value(QStringLiteral("text")).toString());
    return all.join(u'\n');
}

void TextReader::read(const QString& picture, const QRect& area) {
    if (std::exchange(m_running, true)) return;
    Q_EMIT runningChanged();
    QImage image = part(picture, area).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    // Small text is read better when it's larger.
    const double scale = image.isNull() ? 1 : qBound(1.0, double(OcrEngine::MaxImageDimension()) / qMax(image.width(), image.height()), 2.0);
    if (scale > 1) image = image.scaled(image.size() * scale, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (image.width() > int(OcrEngine::MaxImageDimension()) || image.height() > int(OcrEngine::MaxImageDimension())) image = image.scaled(QSize(OcrEngine::MaxImageDimension(), OcrEngine::MaxImageDimension()), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    const double back = image.isNull() ? 1 : double((area.isEmpty() ? image.width() / scale : area.width())) / image.width();
    QThreadPool::globalInstance()->start([self = QPointer(this), image, back, corner = area.isEmpty() ? QPoint() : area.topLeft()] {
        needCom();
        QVariantList lines;
        try {
            const auto engine = image.isNull() ? OcrEngine{nullptr} : OcrEngine::TryCreateFromUserProfileLanguages();
            if (engine) {
                SoftwareBitmap bitmap(BitmapPixelFormat::Bgra8, image.width(), image.height(), BitmapAlphaMode::Premultiplied);
                winrt::Windows::Storage::Streams::Buffer bytes(uint32_t(image.sizeInBytes()));
                bytes.Length(uint32_t(image.sizeInBytes()));
                memcpy(bytes.data(), image.constBits(), size_t(image.sizeInBytes()));
                bitmap.CopyFromBuffer(bytes);
                for (const auto& line : engine.RecognizeAsync(bitmap).get().Lines()) {
                    QRectF box;
                    for (const auto& word : line.Words()) {
                        const auto r = word.BoundingRect();
                        box |= QRectF(r.X, r.Y, r.Width, r.Height);
                    }
                    const auto text = line.Text();
                    lines.append(QVariantMap{{"text", QString::fromWCharArray(text.c_str(), qsizetype(text.size()))}, {"x", corner.x() + box.x() * back}, {"y", corner.y() + box.y() * back}, {"width", box.width() * back}, {"height", box.height() * back}});
                }
            } else if (!image.isNull()) {
                qWarning() << "None of your languages has text recognition installed. Settings, Time & language, Language";
            }
        } catch (const winrt::hresult_error& error) {
            qWarning().noquote() << "Reading text:" << QString::fromWCharArray(error.message().c_str());
        }
        queue(qApp, [self, lines] {
            if (!self) return;
            self->m_lines = lines;
            self->m_running = false;
            Q_EMIT self->runningChanged();
            Q_EMIT self->finished();
        });
    });
}
