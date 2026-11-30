/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 */

#include <gtest/gtest.h>

#include "../voicestudiostaffmap.h"

using namespace mu::notation::voice;

TEST(VoiceStudioStaffMap, OrchestralScoreDoesNotDefaultToFirstFourInstruments)
{
    const QStringList names { "Flute", "Clarinet", "Trumpet", "Trombone", "Drums", "Solo Alto",
                              "Choir Soprano", "Choir Alto", "Choir Tenor", "Choir Bass", "Violin" };
    const QVariantList parts = suggestChoirStaves(names);
    ASSERT_EQ(parts.size(), 4);
    const QStringList roles { "S", "A", "T", "B" };
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(parts[i].toMap().value("name").toString(), roles[i]);
        EXPECT_EQ(parts[i].toMap().value("staff").toInt(), i + 6);
    }
}

TEST(VoiceStudioStaffMap, InstrumentOnlyScoreHasNoSuggestedSinger)
{
    EXPECT_TRUE(suggestChoirStaves({ "Flute", "Alto Saxophone", "Bass Clarinet", "Double Bass" }).isEmpty());
}

TEST(VoiceStudioStaffMap, AmbiguousOrUnlabelledPartsAreNotGuessed)
{
    const QStringList names { "Bass Clarinet", "Solo Alto", "Coro Soprano", "Choir Soprano", "Coro Alto Tenor",
                              "Trombone", "Tenor", "Basso" };
    const QVariantList parts = suggestChoirStaves(names);
    ASSERT_EQ(parts.size(), 2);
    EXPECT_EQ(parts[0].toMap().value("name").toString(), "T");
    EXPECT_EQ(parts[0].toMap().value("staff").toInt(), 6);
    EXPECT_EQ(parts[1].toMap().value("name").toString(), "B");
    EXPECT_EQ(parts[1].toMap().value("staff").toInt(), 7);
}
