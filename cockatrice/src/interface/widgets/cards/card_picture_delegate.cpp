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
#include <QRect>
#include <QStyleOptionViewItem>
#include <cmath>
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
    // Fit the picture into the cell and center it, like CardInfoPictureWidget does.
    const qreal ratio = painter->device()->devicePixelRatioF();
    const QPixmap cell =
        CardArtUtils::cardCellPicture(pixmap, card, cardArea.size(), ratio, settings.getRoundCardCorners(),
                                      settings.getAutoRotateSidewaysLayoutCards());

    const QSize pictureSize = cell.deviceIndependentSize().toSize();
    // An item view paints with SmoothPixmapTransform, and under that hint Qt sends a picture through its generic
    // span pipeline. At a whole device pixel ratio the cell is exactly at device size and loses nothing without it.
    const bool smooth = painter->testRenderHint(QPainter::SmoothPixmapTransform);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, smooth && ratio != std::floor(ratio));
    painter->drawPixmap(cardArea.center().x() - pictureSize.width() / 2,
                        cardArea.center().y() - pictureSize.height() / 2, cell);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, smooth);
}

QSize CardPictureDelegate::sizeHint(const QStyleOptionViewItem & /*option*/, const QModelIndex & /*index*/) const
{
    return cardSize + QSize(SPACING, SPACING);
}
