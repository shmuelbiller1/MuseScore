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

#include <cmath>
#include <vector>

#include "../voicestudiodsp.h"
#include "../voicestudioclip.h"
#include "../voicestudiomp3.h"
#include "../voicestudiovowel.h"

using namespace mu::notation::voice;

TEST(VoiceStudioDsp, NotationOnlyVowelsUseWrittenFundamentalWithDistinctRoleSpectra)
{
    const int rate = 24000;
    for (double hz : { 110.0, 220.0, 440.0 }) {
        const auto sopranoTable = vowelTable(VowelRole::Soprano, hz, rate);
        const auto altoTable = vowelTable(VowelRole::Alto, hz, rate);
        const auto tenorTable = vowelTable(VowelRole::Tenor, hz, rate);
        const auto bassTable = vowelTable(VowelRole::Bass, hz, rate);
        const auto soprano = synthesizeVowel(sopranoTable, hz, rate, rate / 2);
        const auto alto = synthesizeVowel(altoTable, hz, rate, rate / 2);
        const auto tenor = synthesizeVowel(tenorTable, hz, rate, rate / 2);
        const auto bass = synthesizeVowel(bassTable, hz, rate, rate / 2);
        ASSERT_EQ(soprano.size(), size_t(rate / 2));
        ASSERT_EQ(bass.size(), soprano.size());
        double difference = 0;
        double altoDifference = 0;
        double tenorDifference = 0;
        double fundamental = 0;
        double energy = 0;
        for (int i = rate / 8; i < rate / 4; ++i) {
            difference += std::abs(soprano[i] - bass[i]);
            altoDifference += std::abs(soprano[i] - alto[i]);
            tenorDifference += std::abs(tenor[i] - bass[i]);
            fundamental += soprano[i] * std::sin(2 * 3.141592653589793 * hz * i / rate);
            energy += soprano[i] * soprano[i];
        }
        EXPECT_GT(difference, 10); // Changing timbre at the SAME sounding note.
        EXPECT_GT(altoDifference, 10);
        EXPECT_GT(tenorDifference, 10);
        EXPECT_GT(std::abs(fundamental), 0.1);
        EXPECT_GT(energy, 0.1);
        EXPECT_EQ(soprano.front(), 0);
        EXPECT_EQ(soprano.back(), 0);
    }
    EXPECT_TRUE(synthesizeVowel({}, 220, rate, 100).empty());
    EXPECT_TRUE(vowelTable(VowelRole::Bass, 20, rate) == std::vector<float>(2048, 0));
    const auto deepBass = vowelTable(VowelRole::Bass, 40, rate);
    EXPECT_GT(*std::max_element(deepBass.begin(), deepBass.end()), 0);
}

TEST(VoiceStudioDsp, PreservesRequestedPitchAndOutputDuration)
{
    const int rate = 16000;
    std::vector<float> source(rate);
    for (int i = 0; i < rate; ++i) {
        source[i] = float(0.35 * std::sin(2 * 3.141592653589793 * 220 * i / rate));
    }
    EXPECT_NEAR(estimatePitch(source, rate, 1000, 6000), 220, 5);
    const auto bass = synthesize(source, rate, 1000, 6000, 196, rate);
    EXPECT_EQ(bass.size(), size_t(rate));
    EXPECT_NEAR(estimatePitch(bass, rate, rate / 2, rate * 3 / 4), 196, 6);
    const auto longer = synthesize(source, rate, 1000, 6000, 196, rate * 2);
    EXPECT_EQ(longer.size(), size_t(rate * 2));
    EXPECT_NEAR(estimatePitch(longer, rate, rate, rate + rate / 4), 196, 6);
}

TEST(VoiceStudioDsp, OneSourceCanRenderBassAloneOrFourIndependentWrittenTargets)
{
    const int rate = 16000;
    std::vector<float> take(rate);
    for (int i = 0; i < rate; ++i) {
        take[i] = float(0.3 * std::sin(2 * 3.141592653589793 * 220 * i / rate));
    }
    const auto bass = synthesize(take, rate, 1000, 6000, 196, rate / 2);
    EXPECT_NEAR(estimatePitch(bass, rate, rate / 4, rate / 4 + 2000), 196, 6);
    const auto plan = prepare(take, rate, 1000, 6000);
    for (double writtenHz : { 196.0, 246.94, 293.66, 392.0 }) {
        const auto voice = synthesize(take, rate, plan, writtenHz, rate / 2);
        EXPECT_NEAR(estimatePitch(voice, rate, rate / 4, rate / 4 + 2000), writtenHz, 10);
    }
}

TEST(VoiceStudioClip, UntaggedNotesBorrowSourceButKeepWrittenPitchAndTiming)
{
    QJsonObject tagged;
    tagged.insert("tick", 0);
    tagged.insert("track", 0);
    tagged.insert("noteIndex", 0);
    tagged.insert("sourceStartMs", 100);
    tagged.insert("sourceEndMs", 650);
    tagged.insert("outputPitch", 65);
    tagged.insert("scoreOffsetTicks", 240);
    tagged.insert("stretch", 1.5);
    QJsonArray clips;
    clips.append(tagged);

    const QJsonObject sameNote = clipForWrittenNote(clips, 0, 0, 0);
    EXPECT_EQ(sameNote.value("outputPitch").toInt(), 65);
    EXPECT_EQ(sameNote.value("scoreOffsetTicks").toInt(), 240);

    const QJsonObject nextNote = clipForWrittenNote(clips, 480, 0, 0);
    EXPECT_EQ(nextNote.value("sourceStartMs").toInt(), 100);
    EXPECT_EQ(nextNote.value("sourceEndMs").toInt(), 650);
    EXPECT_FALSE(nextNote.contains("outputPitch"));
    EXPECT_FALSE(nextNote.contains("scoreOffsetTicks"));
    EXPECT_FALSE(nextNote.contains("stretch"));
    EXPECT_EQ(nextNote.value("outputPitch").toInt(72), 72);
    EXPECT_EQ(nextNote.value("scoreOffsetTicks").toInt(), 0);
    EXPECT_DOUBLE_EQ(nextNote.value("stretch").toDouble(1), 1);
}

TEST(VoiceStudioClip, RejectsOffsetsBeforePlaybackStarts)
{
    EXPECT_TRUE(clipStartsBeforePlayback(0, -1));
    EXPECT_TRUE(clipStartsBeforePlayback(480, -481));
    EXPECT_FALSE(clipStartsBeforePlayback(480, -480));
    EXPECT_FALSE(clipStartsBeforePlayback(0, 0));
}

TEST(VoiceStudioDsp, RejectsSilenceAndInvalidRanges)
{
    std::vector<float> silent(16000, 0);
    EXPECT_THROW(estimatePitch(silent, 16000, 0, 6000), std::runtime_error);
    EXPECT_THROW(synthesize(silent, 16000, 0, 6000, 196, 16000), std::runtime_error);
    EXPECT_THROW(synthesize(silent, 16000, -1, 6000, 196, 16000), std::runtime_error);
    EXPECT_THROW(synthesize(silent, 16000, 0, 6000, 196, 0), std::runtime_error);
    EXPECT_THROW(synthesize(silent, 16000, 0, 6000, 2000, 16000), std::runtime_error);
}

#ifdef MUE_VOICE_STUDIO_MP3
TEST(VoiceStudioDsp, EncodesProcessedMixAsRealMp3)
{
    const int rate = 16000;
    std::vector<float> source(rate);
    for (int i = 0; i < rate; ++i) {
        source[i] = float(0.25 * std::sin(2 * 3.141592653589793 * 220 * i / rate));
    }
    const QByteArray mp3 = encodeProcessedMp3(source, rate);
    ASSERT_GT(mp3.size(), 1000);
    const bool hasId3 = mp3.startsWith("ID3");
    const bool hasFrameSync = uchar(mp3.at(0)) == 0xff && (uchar(mp3.at(1)) & 0xe0) == 0xe0;
    EXPECT_TRUE(hasId3 || hasFrameSync);
    EXPECT_TRUE(encodeProcessedMp3({}, rate).isEmpty());
}
#endif
