#include "settings_manager.h"

#ifdef Q_OS_WASM
#include <QHash>
#include <memory>

// A new QSettings checks its file, and in a browser that check is a call into JavaScript.
// Only this process writes the file there, so each thread keeps one object per file for reading.
static QSettings &settingsForReading(const QString &settingPath)
{
    thread_local QHash<QString, std::shared_ptr<QSettings>> perFile;
    std::shared_ptr<QSettings> &settings = perFile[settingPath];
    if (!settings) {
        settings = std::make_shared<QSettings>(settingPath, QSettings::IniFormat);
    }
    return *settings;
}
#else
static QSettings settingsForReading(const QString &settingPath)
{
    return QSettings(settingPath, QSettings::IniFormat);
}
#endif

SettingsManager::SettingsManager(const QString &_settingPath,
                                 const QString &_defaultGroup,
                                 const QString &_defaultSubGroup,
                                 QObject *parent)
    : QObject(parent), settingPath(_settingPath), defaultGroup(_defaultGroup), defaultSubGroup(_defaultSubGroup)
{
}

QSettings SettingsManager::getSettings() const
{
    // Do not store the QSettings instance in a field, as that is not threadsafe (see #6747)
    return QSettings(settingPath, QSettings::IniFormat);
}

void SettingsManager::setValue(const QVariant &value, const QString &name)
{
    auto settings = getSettings();

    if (!defaultGroup.isEmpty()) {
        settings.beginGroup(defaultGroup);
    }

    if (!defaultSubGroup.isEmpty()) {
        settings.beginGroup(defaultSubGroup);
    }

    settings.setValue(name, value);

    if (!defaultSubGroup.isEmpty()) {
        settings.endGroup();
    }

    if (!defaultGroup.isEmpty()) {
        settings.endGroup();
    }
}

void SettingsManager::setValue(const QVariant &value,
                               const QString &name,
                               const QString &group,
                               const QString &subGroup)
{
    auto settings = getSettings();

    if (!group.isEmpty()) {
        settings.beginGroup(group);
    }

    if (!subGroup.isEmpty()) {
        settings.beginGroup(subGroup);
    }

    settings.setValue(name, value);

    if (!subGroup.isEmpty()) {
        settings.endGroup();
    }

    if (!group.isEmpty()) {
        settings.endGroup();
    }
}

void SettingsManager::deleteValue(const QString &name)
{
    auto settings = getSettings();

    if (!defaultGroup.isEmpty()) {
        settings.beginGroup(defaultGroup);
    }

    if (!defaultSubGroup.isEmpty()) {
        settings.beginGroup(defaultSubGroup);
    }

    settings.remove(name);

    if (!defaultSubGroup.isEmpty()) {
        settings.endGroup();
    }

    if (!defaultGroup.isEmpty()) {
        settings.endGroup();
    }
}

void SettingsManager::deleteValue(const QString &name, const QString &group, const QString &subGroup)
{
    auto settings = getSettings();

    if (!group.isEmpty()) {
        settings.beginGroup(group);
    }

    if (!subGroup.isEmpty()) {
        settings.beginGroup(subGroup);
    }

    settings.remove(name);

    if (!subGroup.isEmpty()) {
        settings.endGroup();
    }

    if (!group.isEmpty()) {
        settings.endGroup();
    }
}

QVariant SettingsManager::getValue(const QString &name) const
{
    auto &&settings = settingsForReading(settingPath);

    if (!defaultGroup.isEmpty()) {
        settings.beginGroup(defaultGroup);
    }

    if (!defaultSubGroup.isEmpty()) {
        settings.beginGroup(defaultSubGroup);
    }

    QVariant value = settings.value(name);

    if (!defaultSubGroup.isEmpty()) {
        settings.endGroup();
    }

    if (!defaultGroup.isEmpty()) {
        settings.endGroup();
    }

    return value;
}

QVariant SettingsManager::getValue(const QString &name, const QString &group, const QString &subGroup) const
{
    auto &&settings = settingsForReading(settingPath);

    QString effectiveGroup = group.isEmpty() ? defaultGroup : group;
    QString effectiveSubGroup = subGroup.isEmpty() ? defaultSubGroup : subGroup;

    if (!effectiveGroup.isEmpty()) {
        settings.beginGroup(effectiveGroup);
    }

    if (!effectiveSubGroup.isEmpty()) {
        settings.beginGroup(effectiveSubGroup);
    }

    QVariant value = settings.value(name);

    if (!effectiveSubGroup.isEmpty()) {
        settings.endGroup();
    }

    if (!effectiveGroup.isEmpty()) {
        settings.endGroup();
    }

    return value;
}

QVariant SettingsManager::getValue(const QString &name,
                                   const QString &group,
                                   const QString &subGroup,
                                   const QVariant &defaultValue) const
{
    auto &&settings = settingsForReading(settingPath);

    QString effectiveGroup = group.isEmpty() ? defaultGroup : group;
    QString effectiveSubGroup = subGroup.isEmpty() ? defaultSubGroup : subGroup;

    if (!effectiveGroup.isEmpty()) {
        settings.beginGroup(effectiveGroup);
    }

    if (!effectiveSubGroup.isEmpty()) {
        settings.beginGroup(effectiveSubGroup);
    }

    QVariant value = settings.value(name, defaultValue);

    if (!effectiveSubGroup.isEmpty()) {
        settings.endGroup();
    }

    if (!effectiveGroup.isEmpty()) {
        settings.endGroup();
    }

    return value;
}

bool SettingsManager::containsValue(const QString &name) const
{
    auto settings = getSettings();

    if (!defaultGroup.isEmpty()) {
        settings.beginGroup(defaultGroup);
    }

    if (!defaultSubGroup.isEmpty()) {
        settings.beginGroup(defaultSubGroup);
    }

    const bool present = settings.contains(name);

    if (!defaultSubGroup.isEmpty()) {
        settings.endGroup();
    }

    if (!defaultGroup.isEmpty()) {
        settings.endGroup();
    }

    return present;
}

bool SettingsManager::containsValue(const QString &name, const QString &group, const QString &subGroup) const
{
    auto settings = getSettings();

    QString effectiveGroup = group.isEmpty() ? defaultGroup : group;
    QString effectiveSubGroup = subGroup.isEmpty() ? defaultSubGroup : subGroup;

    if (!effectiveGroup.isEmpty()) {
        settings.beginGroup(effectiveGroup);
    }

    if (!effectiveSubGroup.isEmpty()) {
        settings.beginGroup(effectiveSubGroup);
    }

    const bool present = settings.contains(name);

    if (!effectiveSubGroup.isEmpty()) {
        settings.endGroup();
    }

    if (!effectiveGroup.isEmpty()) {
        settings.endGroup();
    }

    return present;
}

QSettings::Status SettingsManager::batchWrite(std::function<void(QSettings &)> batchWriteFunction)
{
    auto settings = getSettings();
    batchWriteFunction(settings);
    settings.sync(); // single flush
    return settings.status();
}

/**
 * Calls sync on the underlying QSettings object
 */
void SettingsManager::sync()
{
    auto settings = getSettings();

    settings.sync();
}
