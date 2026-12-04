#include "deck_preview_deck_tags_display_widget.h"

#include "../../../../client/settings/cache_settings.h"
#include "../../../deck_loader/deck_loader.h"
#include "../../general/layout_containers/flow_widget.h"
#include "../../utility/non_blocking_dialogs.h"
#include "deck_preview_tag_addition_widget.h"
#include "deck_preview_tag_dialog.h"
#include "deck_preview_tag_display_widget.h"
#include "libcockatrice/deck_list/deck_list.h"

#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QHBoxLayout>
#include <QSizePolicy>
#include <libcockatrice/deck_list/deck_file_format.h>
#include <libcockatrice/deck_list/loaded_deck.h>
#include <libcockatrice/settings/paths_settings.h>
#include <libcockatrice/utility/qt_utils.h>
#include <memory>
#include <optional>
#include <qnamespace.h>

DeckPreviewDeckTagsDisplayWidget::DeckPreviewDeckTagsDisplayWidget(QWidget *_parent, const QStringList &_tags)
    : QWidget(_parent), currentTags(_tags)
{

    setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Minimum);

    // Create layout
    auto *layout = QtUtils::makeLayout<QHBoxLayout>(this);

    setFixedHeight(100);

    flowWidget = new FlowWidget(this, Qt::Horizontal, Qt::ScrollBarAlwaysOff, Qt::ScrollBarAsNeeded);

    layout->addWidget(flowWidget);

    refreshTags();
}

void DeckPreviewDeckTagsDisplayWidget::setTags(const QStringList &_tags)
{
    currentTags = _tags;
    refreshTags();
}

void DeckPreviewDeckTagsDisplayWidget::refreshTags()
{
    flowWidget->clearLayout();

    for (const QString &tag : currentTags) {
        flowWidget->addWidget(new DeckPreviewTagDisplayWidget(this, tag));
    }

    auto tagAdditionWidget = new DeckPreviewTagAdditionWidget(this, tr("Edit tags ..."));
    // Queued so the modal tag dialog (and its nested event loop) runs after the mouse press
    // has been fully delivered, instead of inside the clicked widget's mousePressEvent. The
    // dialog may end up deleting the clicked widget via refreshTags() or a preview rebuild.
    connect(tagAdditionWidget, &DeckPreviewTagAdditionWidget::tagClicked, this,
            &DeckPreviewDeckTagsDisplayWidget::openTagEditDlg, Qt::QueuedConnection);
    flowWidget->addWidget(tagAdditionWidget);
}

void DeckPreviewDeckTagsDisplayWidget::setKnownTagsProvider(const std::function<QStringList()> &provider)
{
    knownTagsProvider = provider;
}

void DeckPreviewDeckTagsDisplayWidget::setConversionPromptHandler(
    const std::function<void(std::function<void()> thenAllowed)> &handler)
{
    conversionPromptHandler = handler;
}

/**
 * Gets the filepath of all files (no directories) in target directory and all subdirectories
 */
static QStringList getAllFiles(const QString &filePath)
{
    QStringList allFiles;

    // QDirIterator with QDir::Files ensures only files are listed (no directories)
    QDirIterator it(filePath, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);

    while (it.hasNext()) {
        allFiles << it.next(); // Add each file path to the list
    }

    return allFiles;
}

/**
 * Gets all tags that appear in the deck folder
 */
static QStringList findAllKnownTags()
{
    QStringList allFiles = getAllFiles(SettingsCache::instance().paths().getDeckPath());

    QStringList knownTags;
    for (const QString &file : allFiles) {
        std::optional<LoadedDeck> deckOpt =
            DeckLoader::loadFromFile(file, DeckFileFormat::getFormatFromName(file), false);
        QStringList tags = deckOpt.has_value() ? deckOpt->deckList.getTags() : QStringList();
        knownTags.append(tags);
        knownTags.removeDuplicates();
    }

    return knownTags;
}

void DeckPreviewDeckTagsDisplayWidget::openTagEditDlg()
{
    // The deck editor path has no conversion prompt; the VDS path registers one.
    if (conversionPromptHandler) {
        conversionPromptHandler(Dialogs::whileAlive(this, [this] { openTagDialog(); }));
        return;
    }
    openTagDialog();
}

void DeckPreviewDeckTagsDisplayWidget::openTagDialog()
{
    const QStringList knownTags = knownTagsProvider ? knownTagsProvider() : findAllKnownTags();
    auto dialog = std::make_unique<DeckPreviewTagDialog>(knownTags, currentTags);
    const DeckPreviewTagDialog *tagDialog = dialog.get();
    Dialogs::open(dialog.release(), Dialogs::whileAlive(this, [this, tagDialog](int result) {
                      if (result != QDialog::Accepted) {
                          return;
                      }
                      QStringList updatedTags = tagDialog->getActiveTags();
                      if (updatedTags != currentTags) {
                          setTags(updatedTags);
                          emit tagsChanged(updatedTags);
                      }
                  }));
}
