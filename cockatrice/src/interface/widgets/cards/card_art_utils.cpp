#include "card_art_utils.h"

#include "libcockatrice/card/card_info.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QRect>
#include <QSize>
#include <QTransform>
#include <cmath>
#include <libcockatrice/card/printing/exact_card.h>
#include <qnamespace.h>

namespace CardArtUtils
{
QPixmap rotateSidewaysLayoutArt(const QPixmap &art, const ExactCard &card)
{
    if (!card.getInfo().getUiAttributes().landscapeOrientation) {
        return art;
    }

    QTransform transform;
    transform.rotate(90);
    return art.transformed(transform, Qt::SmoothTransformation);
}

QPixmap cropCardArt(const QPixmap &art, const ExactCard &card)
{
    if (art.isNull()) {
        return {};
    }

    const QPixmap source = rotateSidewaysLayoutArt(art, card);
    const bool landscape = card.getInfo().getUiAttributes().landscapeOrientation;
    const QSize size = source.size();
    const int marginX = size.width() * 0.07;
    // Landscape name boxes extend below 5% of the upright image. Remove the
    // whole box here, rather than relying on the banner's narrow viewport to
    // hide it: the same saved offset is also used by the taller profile popup.
    const int topMargin = size.height() * (landscape ? 0.15 : 0.11);
    const int bottomMargin = size.height() * 0.45;
    const QRect crop(marginX, topMargin, size.width() - 2 * marginX, size.height() - topMargin - bottomMargin);
    return source.copy(crop.intersected(source.rect()));
}

QPixmap fitCardPicture(const QPixmap &picture, const QSize &area, qreal devicePixelRatio, bool roundedCorners)
{
    if (picture.isNull()) {
        return {};
    }

    const QSize size = picture.deviceIndependentSize().toSize().scaled(area, Qt::KeepAspectRatio);
    const QRectF target(QPointF(0, 0), QSizeF(size));
    const qreal radius = roundedCorners ? 0.05 * static_cast<qreal>(size.width()) : 0.0;

    QPixmap fitted(size * devicePixelRatio);
    fitted.setDevicePixelRatio(devicePixelRatio);
    fitted.fill(Qt::transparent);

    QPainter painter(&fitted);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath shape;
    shape.addRoundedRect(target, radius, radius);
    painter.setClipPath(shape);
    // Source rect is in device pixels, target in logical ones: drawPixmap scales
    // between them without the device pixel ratio being applied twice.
    painter.drawPixmap(target, picture, QRectF(picture.rect()));
    painter.end();
    return fitted;
}

QPixmap cardCellPicture(const QPixmap &picture,
                        const ExactCard &card,
                        const QSize &area,
                        qreal devicePixelRatio,
                        bool roundedCorners,
                        bool rotateSideways)
{
    const bool rotate = rotateSideways && card.getInfo().getUiAttributes().landscapeOrientation;
    // Qt for WebAssembly repaints the whole grid at each scroll step, and scaling and clipping every
    // card then costs a tenth of a second: the finished picture is kept.
    const QString key = QStringLiteral("card_cell_%1_%2x%3_%4_%5%6")
                            .arg(picture.cacheKey())
                            .arg(area.width())
                            .arg(area.height())
                            .arg(devicePixelRatio)
                            .arg(roundedCorners)
                            .arg(rotate);
    QPixmap cell;
    if (!QPixmapCache::find(key, &cell)) {
        cell = fitCardPicture(rotate ? rotateSidewaysLayoutArt(picture, card) : picture, area, devicePixelRatio,
                              roundedCorners);
#ifdef Q_OS_WASM
        // An opaque window's image is RGBX-ordered there and a pixmap BGRA-ordered. Qt blends a picture of the
        // window's order in one pass, but only at a whole ratio: at others the delegate keeps the smooth hint.
        if (devicePixelRatio == std::floor(devicePixelRatio)) {
            cell = QPixmap::fromImage(cell.toImage().convertToFormat(QImage::Format_RGBA8888_Premultiplied),
                                      Qt::NoFormatConversion);
        }
#endif
        QPixmapCache::insert(key, cell);
    }
    return cell;
}
} // namespace CardArtUtils
