/***************************************************************************
 *   Copyright (C) 2026 by Bruno Alexandre Rosa                            *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, see <https://www.gnu.org/licenses/>. *
 ***************************************************************************/

#include "settings/cache_settings.h"
#include "sound_engine.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <emscripten.h>
#include <libcockatrice/settings/sound_settings.h>

#define DEFAULT_THEME_NAME "Default"
#define TEST_SOUND_FILENAME "player_join"

// Paths below the page, such as sounds/Default/tap_card.wav: the site serves what cockatrice/sounds holds.
static const QStringList &servedSounds()
{
    static const QStringList files = QStringLiteral(COCKATRICE_WEB_SOUNDS).split(':', Qt::SkipEmptyParts);
    return files;
}

SoundEngine::SoundEngine(QObject *parent) : QObject(parent), audioOutput(nullptr), player(nullptr)
{
    for (const QString &file : servedSounds()) {
        const QFileInfo info(file);
        availableThemes.insert(info.dir().dirName(), info.path());
    }
    ensureThemeDirectoryExists();
    connect(&SettingsCache::instance().sound(), &SoundSettings::soundThemeChanged, this,
            &SoundEngine::themeChangedSlot);
    connect(&SettingsCache::instance().sound(), &SoundSettings::soundEnabledChanged, this,
            &SoundEngine::soundEnabledChanged);
    themeChangedSlot();
}

SoundEngine::~SoundEngine() = default;

void SoundEngine::soundEnabledChanged()
{
    if (!SettingsCache::instance().sound().getSoundEnabled()) {
        MAIN_THREAD_EM_ASM(globalThis.cockatriceSound?.pause());
    }
}

void SoundEngine::playSound(const QString &fileName)
{
    const SoundSettings &settings = SettingsCache::instance().sound();
    const auto file = audioData.constFind(fileName);
    if (!settings.getSoundEnabled() || file == audioData.constEnd()) {
        return;
    }
    // One element for every sound: a new source ends the sound before it, as the desktop's one player does.
    MAIN_THREAD_EM_ASM(
        {
            const audio = globalThis.cockatriceSound || (globalThis.cockatriceSound = new Audio());
            audio.src = UTF8ToString($0);
            audio.volume = $1 / 100;
            audio.play().catch(function(){});
        },
        file->toUtf8().constData(), settings.getMasterVolume());
}

void SoundEngine::testSound()
{
    playSound(TEST_SOUND_FILENAME);
}

void SoundEngine::ensureThemeDirectoryExists()
{
    SoundSettings &settings = SettingsCache::instance().sound();
    if (!availableThemes.contains(settings.getSoundThemeName())) {
        settings.setSoundThemeName(DEFAULT_THEME_NAME);
    }
}

QStringMap &SoundEngine::getAvailableThemes()
{
    return availableThemes;
}

void SoundEngine::themeChangedSlot()
{
    const QString theme = availableThemes.value(SettingsCache::instance().sound().getSoundThemeName());
    audioData.clear();
    for (const QString &file : servedSounds()) {
        const QFileInfo info(file);
        if (info.path() == theme) {
            audioData.insert(info.completeBaseName(), file);
        }
    }
}
