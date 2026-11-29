/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <gtest/gtest.h>

#include "engraving/dom/chordrest.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/segment.h"
#include "engraving/editing/transaction/transaction.h"
#include "engraving/editing/transaction/undostack.h"

#include "engraving/compat/scoreaccess.h"
#include "utils/scorerw.h"

using namespace mu::engraving;

class Engraving_DynamicTests : public ::testing::Test
{
};

//---------------------------------------------------------
//    read write test
//---------------------------------------------------------

TEST_F(Engraving_DynamicTests, test1)
{
    MasterScore* score = compat::ScoreAccess::createMasterScore(nullptr);

    Dynamic* dynamic = new Dynamic(score->dummy());
    dynamic->setDynamicType(DynamicType(1));

    Dynamic* d;

    dynamic->setDirection(DirectionV::UP);
    dynamic->setPropertyFlags(Pid::DIRECTION, PropertyFlags::UNSTYLED);
    d = toDynamic(ScoreRW::writeReadElement(dynamic));
    EXPECT_EQ(d->direction(), DirectionV::UP);
    delete d;

    dynamic->setDirection(DirectionV::DOWN);
    dynamic->setPropertyFlags(Pid::DIRECTION, PropertyFlags::UNSTYLED);
    d = toDynamic(ScoreRW::writeReadElement(dynamic));
    EXPECT_EQ(d->direction(), DirectionV::DOWN);
    delete d;

    dynamic->setVelocity(23);
    d = toDynamic(ScoreRW::writeReadElement(dynamic));
    EXPECT_EQ(d->velocity(), 23);
    delete d;

    dynamic->setVelocity(57);
    d = toDynamic(ScoreRW::writeReadElement(dynamic));
    EXPECT_EQ(d->velocity(), 57);
    delete d;

    dynamic->setProperty(Pid::VELOCITY, 23);
    d = toDynamic(ScoreRW::writeReadElement(dynamic));
    EXPECT_EQ(d->velocity(), 23);
    delete d;

    dynamic->setProperty(Pid::VELOCITY, 57);
    d = toDynamic(ScoreRW::writeReadElement(dynamic));
    EXPECT_EQ(d->velocity(), 57);
    delete d;

    dynamic->setDynamicType(u"Con forza");
    dynamic->setProperty(Pid::VELOCITY, 0);
    d = toDynamic(ScoreRW::writeReadElement(dynamic));
    ASSERT_TRUE(d);
    EXPECT_EQ(d->dynamicType(), DynamicType::OTHER);
    EXPECT_EQ(d->plainText(), u"Con forza");
    EXPECT_EQ(d->getProperty(Pid::VELOCITY).toInt(), 0);
    delete d;

    dynamic->setProperty(Pid::VELOCITY, 96);
    d = toDynamic(ScoreRW::writeReadElement(dynamic));
    ASSERT_TRUE(d);
    EXPECT_EQ(d->getProperty(Pid::VELOCITY).toInt(), 96);
    EXPECT_EQ(d->plainText(), u"Con forza");
    delete d;

    dynamic->setProperty(Pid::AVOID_BARLINES, false);
    dynamic->setPropertyFlags(Pid::AVOID_BARLINES, PropertyFlags::UNSTYLED);
    d = toDynamic(ScoreRW::writeReadElement(dynamic));
    EXPECT_EQ(d->avoidBarLines(), false);

    dynamic->setProperty(Pid::MUSICAL_SYMBOLS_SCALE, 0.5);
    dynamic->setPropertyFlags(Pid::MUSICAL_SYMBOLS_SCALE, PropertyFlags::UNSTYLED);
    d = toDynamic(ScoreRW::writeReadElement(dynamic));
    EXPECT_EQ(d->symbolScale(), 0.5);

    dynamic->setProperty(Pid::CENTER_ON_NOTEHEAD, true);
    dynamic->setPropertyFlags(Pid::CENTER_ON_NOTEHEAD, PropertyFlags::UNSTYLED);
    d = toDynamic(ScoreRW::writeReadElement(dynamic));
    EXPECT_EQ(d->centerOnNotehead(), true);

    delete d;
}

TEST_F(Engraving_DynamicTests, ReplacingDynamicPreservesAuthoredVelocityAndUndo)
{
    MasterScore* score = ScoreRW::readScore(u"test.mscx");
    ASSERT_TRUE(score);
    ChordRest* chordRest = score->firstSegment(SegmentType::ChordRest)->nextChordRest(0);
    ASSERT_TRUE(chordRest);

    auto* existing = new Dynamic(score->dummy());
    existing->setDynamicType(u"f");
    EditData ed;
    ed.dropElement = existing;
    chordRest->drop(score->transactionManager()->currentOrDummyTransaction(), ed);
    ASSERT_EQ(existing->dynamicType(), DynamicType::F);

    score->startCmd(TranslatableString::untranslatable("Replace dynamic"));
    auto* neutral = new Dynamic(score->dummy());
    neutral->setDynamicType(u"norm.");
    neutral->setVelocity(80);
    ed.dropElement = neutral;
    EXPECT_EQ(existing->drop(score->transactionManager()->currentOrDummyTransaction(), ed), existing);
    score->endCmd();
    EXPECT_EQ(existing->dynamicType(), DynamicType::OTHER);
    EXPECT_EQ(existing->plainText(), u"norm.");
    EXPECT_EQ(existing->velocity(), 80);

    score->undoStack()->undo(&ed);
    EXPECT_EQ(existing->dynamicType(), DynamicType::F);
    EXPECT_EQ(existing->velocity(), 96);
    score->undoStack()->redo();
    EXPECT_EQ(existing->dynamicType(), DynamicType::OTHER);
    EXPECT_EQ(existing->velocity(), 80);

    score->startCmd(TranslatableString::untranslatable("Replace dynamic with default"));
    auto* piano = new Dynamic(score->dummy());
    piano->setDynamicType(u"p");
    ed.dropElement = piano;
    existing->drop(score->transactionManager()->currentOrDummyTransaction(), ed);
    score->endCmd();
    EXPECT_EQ(existing->dynamicType(), DynamicType::P);
    EXPECT_EQ(existing->velocity(), 49); // no leftover override from norm.
    delete score;
}
