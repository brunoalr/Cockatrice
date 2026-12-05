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

#include "client/settings/cache_settings.h"
#include "dialog_test_support.h"
#include "interface/theme_manager.h"
#include "interface/widgets/general/home_styled_button.h"

#include <QColor>
#include <QDir>
#include <QFont>
#include <QImage>
#include <QPair>
#include <gtest/gtest.h>
#include <libcockatrice/rng/rng_abstract.h>

ThemeManager *themeManager = nullptr; // NOSONAR: the client declares it extern and assigns it
RNG_Abstract *rng = nullptr;          // NOSONAR: the client declares it extern and assigns it

namespace
{
class HomeStyledButtonLabel : public ::testing::Test
{
protected:
    const QPair<QColor, QColor> colors{Qt::darkBlue, Qt::blue};
    HomeStyledButton changed{QStringLiteral("Connect"), colors};
    HomeStyledButton fresh{QStringLiteral("Connect"), colors};

    void SetUp() override
    {
        changed.resize(300, 100);
        fresh.resize(300, 100);
        changed.grab();
    }

    void expectTheSamePicture()
    {
        EXPECT_EQ(changed.grab().toImage(), fresh.grab().toImage());
    }
};

TEST_F(HomeStyledButtonLabel, FollowsTheText)
{
    changed.setText(QStringLiteral("Disconnect"));
    fresh.setText(QStringLiteral("Disconnect"));

    expectTheSamePicture();
}

TEST_F(HomeStyledButtonLabel, FollowsTheSize)
{
    changed.resize(420, 120);
    fresh.resize(420, 120);

    expectTheSamePicture();
}

TEST_F(HomeStyledButtonLabel, FollowsTheFont)
{
    QFont smaller = changed.font();
    smaller.setPixelSize(20);
    changed.setFont(smaller);
    fresh.setFont(smaller);

    expectTheSamePicture();
}
} // namespace

int main(int argc, char **argv)
{
    return DialogTest::run(argc, argv, QStringLiteral("home-styled-button-test"), [] {
        ThemeManager theme;
        themeManager = &theme;

        const int result = RUN_ALL_TESTS();

        QDir(SettingsCache::instance().getDataPath()).removeRecursively();
        QDir(SettingsCache::instance().getCachePath()).removeRecursively();
        return result;
    });
}
