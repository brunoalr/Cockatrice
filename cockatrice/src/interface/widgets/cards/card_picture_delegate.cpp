#include "card_picture_delegate.h"

#include "../../../client/settings/cache_settings.h"
#include "../../card_picture_loader/card_picture_loader.h"
#include "card_art_utils.h"
#include "card_database_visual_display_model.h"
#include "libcockatrice/card/printing/exact_card.h"
#include "libcockatrice/settings/cards_display_settings.h"

#include <QPaintDevice>
#include <QPainter>
#include <QPixmap>
#include <QPixmapCache>
#include <QRect>
#include <QStyleOptionViewItem>
#include <libcockatrice/card/printing/printing_info.h>

CardPictureDelegate::CardPictureDelegate(CardDatabaseVisualDisplayModel *_model, QObject *parent)
    : QStyledItemDelegate(parent), model(_model)
{
}

void CardPictureDelegate::setCardSize(const QSize &size)
{
    if (cardSize == size) {
        return;
    }

    cardSize = size;
}

void CardPictureDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (model == nullptr) {
        return;
    }

    const ExactCard card = model->cardAt(index.row());
    if (!card) {
        return;
    }

    // The grid cell is the card plus SPACING; give the picture the rest.
    const int inset = SPACING / 2;
    const QRect cardArea = option.rect.adjusted(inset, inset, -inset, -inset);

    QPixmap pixmap;
    CardPictureLoader::getCardBackLoadingInProgressPixmap(pixmap, cardArea.size());
    CardPictureLoader::getPixmap(pixmap, card, cardArea.size());

    if (pixmap.isNull()) {
        return;
    }

    const CardsDisplaySettings &settings = SettingsCache::instance().cardsDisplay();
    const bool rotate = settings.getAutoRotateSidewaysLayoutCards();
    const bool rounded = settings.getRoundCardCorners();
    const qreal ratio = painter->device()->devicePixelRatioF();

    // Qt for WebAssembly repaints the whole grid at each scroll step, and scaling and clipping every
    // card then costs a tenth of a second: the finished picture is kept.
    const QString key = QStringLiteral("card_cell_%1_%2x%3_%4_%5%6")
                            .arg(pixmap.cacheKey())
                            .arg(cardArea.width())
                            .arg(cardArea.height())
                            .arg(ratio)
                            .arg(rounded)
                            .arg(rotate);
    // Fit the picture into the cell and center it, like CardInfoPictureWidget does.
    QPixmap cell;
    if (!QPixmapCache::find(key, &cell)) {
        if (rotate) {
            pixmap = CardArtUtils::rotateSidewaysLayoutArt(pixmap, card);
        }
        cell = CardArtUtils::fitCardPicture(pixmap, cardArea.size(), ratio, rounded);
        QPixmapCache::insert(key, cell);
    }

    const QSize pictureSize = cell.deviceIndependentSize().toSize();
    painter->drawPixmap(cardArea.center().x() - pictureSize.width() / 2,
                        cardArea.center().y() - pictureSize.height() / 2, cell);
}

QSize CardPictureDelegate::sizeHint(const QStyleOptionViewItem & /*option*/, const QModelIndex & /*index*/) const
{
    return cardSize + QSize(SPACING, SPACING);
}
