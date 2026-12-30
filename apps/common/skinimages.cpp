#include "skinimages.h"

#include "desktopentry.h"

#include <QBuffer>
#include <QCache>
#include <QFile>
#include <QImageReader>
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

QColor argb(const QString &hex)
{
    return QColor(QLatin1Char('#') + hex);
}

QString decode(const QString &text)
{
    return QString::fromUtf8(QByteArray::fromBase64(text.toLatin1(), QByteArray::Base64UrlEncoding));
}

// red, orange, yellow or green, and strongly so
bool meansSomething(QRgb p)
{
    const QColor c = QColor::fromRgb(qRed(p), qGreen(p), qBlue(p));
    const int hue = c.hsvHue();
    return c.hsvSaturation() > 140 && c.value() > 110 && (hue < 150 || hue > 335);
}

} // namespace

QImage tintProgramIcon(const QImage &icon, const QColor &line, bool keepSignals)
{
    if (icon.isNull())
        return icon;
    QImage out = icon.convertToFormat(QImage::Format_ARGB32);

    // the line through its colors along which they differ most: two colors
    // equally bright (a red and a green) still come out as two shades
    double n = 0, mean[3] = {0, 0, 0}, cov[3][3] = {};
    double marked = 0;
    const auto each = [&out](auto use) {
        for (int y = 0; y < out.height(); ++y) {
            auto *row = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < out.width(); ++x)
                if (qAlpha(row[x]) > 0)
                    use(row[x]);
        }
    };
    each([&](QRgb p) {
        const double a = qAlpha(p) / 255.0, c[3] = {qRed(p) / 255.0, qGreen(p) / 255.0, qBlue(p) / 255.0};
        n += a;
        for (int i = 0; i < 3; ++i)
            mean[i] += a * c[i];
        if (meansSomething(p))
            marked += a;
    });
    if (n <= 0)
        return out;
    for (double &m : mean)
        m /= n;
    each([&](QRgb p) {
        const double a = qAlpha(p) / 255.0;
        const double d[3] = {qRed(p) / 255.0 - mean[0], qGreen(p) / 255.0 - mean[1], qBlue(p) / 255.0 - mean[2]};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                cov[i][j] += a * d[i] * d[j] / n;
    });
    double axis[3] = {0.45, 0.75, 0.3};
    for (int step = 0; step < 24; ++step) {
        double next[3], length = 0;
        for (int i = 0; i < 3; ++i) {
            next[i] = cov[i][0] * axis[0] + cov[i][1] * axis[1] + cov[i][2] * axis[2];
            length += next[i] * next[i];
        }
        length = std::sqrt(length);
        if (length < 1e-9)
            break;
        for (int i = 0; i < 3; ++i)
            axis[i] = next[i] / length;
    }
    // (its lighter end stays the lighter one)
    if (0.3 * axis[0] + 0.59 * axis[1] + 0.11 * axis[2] < 0)
        for (double &v : axis)
            v = -v;
    const auto along = [&](QRgb p) {
        return (qRed(p) / 255.0 - mean[0]) * axis[0] + (qGreen(p) / 255.0 - mean[1]) * axis[1]
            + (qBlue(p) / 255.0 - mean[2]) * axis[2];
    };
    std::vector<double> values;
    each([&](QRgb p) {
        if (qAlpha(p) > 100)
            values.push_back(along(p));
    });
    double low = 0, high = 0;
    if (!values.empty()) {
        std::sort(values.begin(), values.end());
        low = values[size_t(double(values.size() - 1) * 0.03)];
        high = values[size_t(double(values.size() - 1) * 0.97)];
    }
    // one plain color: all of it bright
    const bool plain = high - low < 0.08;
    // the darkest shade still shows on a dark tile, the lightest is a little lighter than the line
    const auto mix = [](double a, double b, double t) { return a + (b - a) * t; };
    const double dark[3] = {line.redF() * 0.27, line.greenF() * 0.27, line.blueF() * 0.27};
    const double light[3] = {mix(line.redF(), 1, 0.1), mix(line.greenF(), 1, 0.1), mix(line.blueF(), 1, 0.1)};
    const bool keep = keepSignals && marked > 0 && marked < 0.35 * n;
    each([&](QRgb &p) {
        if (keep && meansSomething(p))
            return;
        const double t = plain ? 0.8 : std::clamp((along(p) - low) / (high - low), 0.0, 1.0);
        p = qRgba(int(255 * mix(dark[0], light[0], t)), int(255 * mix(dark[1], light[1], t)),
                  int(255 * mix(dark[2], light[2], t)), qAlpha(p));
    });
    return out;
}

SkinImageProvider::SkinImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QString SkinImageProvider::encode(const QString &text)
{
    return QString::fromLatin1(text.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QImage SkinImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QSize want = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(32, 32);
    // (kept: a menu's icons are asked for again each time it opens)
    static QMutex mutex;
    static QCache<QString, QImage> cache(4 * 1024 * 1024);
    const QString key = QStringLiteral("%1 %2 %3").arg(want.width()).arg(want.height()).arg(id);
    {
        QMutexLocker lock(&mutex);
        if (const QImage *kept = cache.object(key)) {
            if (size)
                *size = kept->size();
            return *kept;
        }
    }

    const QStringList part = id.split(QLatin1Char('/'));
    QImage image;
    if (part.size() == 3 && part[0] == QLatin1String("mark")) {
        QFile file(decode(part[2]));
        const QColor color = argb(part[1]);
        if (file.open(QIODevice::ReadOnly) && color.isValid()) {
            QByteArray svg = file.read(64 * 1024);
            svg.replace("currentColor", color.name(QColor::HexRgb).toLatin1());
            QBuffer buffer(&svg);
            QImageReader reader(&buffer, "svg");
            reader.setScaledSize(want);
            const QImage drawn = reader.read();
            image = QImage(want, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter p(&image);
            p.setOpacity(color.alphaF());
            p.drawImage(QRect(QPoint(0, 0), want), drawn);
        }
    } else if (part.size() == 4 && part[0] == QLatin1String("app")) {
        const QColor line = argb(part[1]), tile = argb(part[2]);
        const bool tiled = want.width() >= 24;
        const QSize inner = tiled ? QSize(qRound(want.width() * 0.75), qRound(want.height() * 0.75)) : want;
        AppIconProvider icons;
        const QImage own = tintProgramIcon(icons.requestImage(decode(part[3]), nullptr, inner), line);
        if (!own.isNull()) {
            image = QImage(want, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            if (tiled) {
                QPainterPath box;
                const double r = want.width() * 0.22, w = want.width() / 32.0;
                box.addRoundedRect(QRectF(w / 2, w / 2, want.width() - w, want.height() - w), r, r);
                QColor edge = line;
                edge.setAlphaF(0.35F);
                p.fillPath(box, tile);
                p.strokePath(box, QPen(edge, w));
            }
            const QSize fit = own.size().scaled(inner, Qt::KeepAspectRatio);
            p.drawImage(QRectF((want.width() - fit.width()) / 2.0, (want.height() - fit.height()) / 2.0,
                               fit.width(), fit.height()), own);
        }
    }
    if (!image.isNull()) {
        QMutexLocker lock(&mutex);
        cache.insert(key, new QImage(image), int(image.sizeInBytes()));
    }
    if (size)
        *size = image.size();
    return image;
}
