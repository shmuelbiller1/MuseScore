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
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace mu::notation::voice {
// A small, deterministic OFFLINE vowel oscillator. These are four different
// resonant spectra, NOT recordings of four singers or a child voice. The
// fundamental is determined solely by the written sounding MIDI pitch.
enum class VowelRole : unsigned char {
    Soprano, Alto, Tenor, Bass
};

inline std::vector<float> vowelTable(VowelRole role, double hz, int rate)
{
    constexpr int tableSize = 2048;
    constexpr double pi = 3.141592653589793;
    const std::array<std::array<double, 3>, 4> formants { {
        { 850, 2050, 3200 }, // bright upper vowel, not a child sample
        { 700, 1350, 2750 },
        { 570, 1250, 2450 },
        { 440, 1050, 2250 }
    } };
    const std::array<double, 3> widths { 160, 270, 380 };
    const auto& centers = formants[size_t(role)];
    std::vector<float> table(tableSize);
    if (hz < 50 || hz > 1400 || rate < 8000) {
        return table;
    }
    const int partials = std::min(80, int(rate * 0.46 / hz));
    for (int harmonic = 1; harmonic <= partials; ++harmonic) {
        const double frequency = harmonic * hz;
        double envelope = 0.11; // keep a detectable fundamental for low parts
        for (int band = 0; band < 3; ++band) {
            const double distance = (frequency - centers[band]) / widths[band];
            envelope += (band == 0 ? 1.8 : band == 1 ? 1.2 : 0.65) * std::exp(-0.5 * distance * distance);
        }
        const double amplitude = envelope / std::pow(harmonic, 1.17);
        for (int i = 0; i < tableSize; ++i) {
            table[i] += float(amplitude * std::sin(2 * pi * harmonic * i / tableSize));
        }
    }
    float peak = 0;
    for (float sample : table) {
        peak = std::max(peak, std::abs(sample));
    }
    if (peak > 0) {
        for (float& sample : table) {
            sample *= 0.53f / peak;
        }
    }
    return table;
}

inline std::vector<float> synthesizeVowel(const std::vector<float>& table, double hz, int rate, int frames)
{
    if (table.empty() || rate < 8000 || frames <= 0 || hz <= 0) {
        return {};
    }
    std::vector<float> result(size_t(frames), 0.0f);
    const int attack = std::max(1, std::min(frames / 4, rate / 35));
    const int release = std::max(1, std::min(frames / 4, rate / 11));
    double phase = 0;
    const double step = hz * table.size() / rate;
    for (int i = 0; i < frames; ++i) {
        const int index = int(phase);
        const double fraction = phase - index;
        const float sample = float(table[size_t(index)] * (1 - fraction)
                                   + table[size_t((index + 1) % int(table.size()))] * fraction);
        const float envelope = std::min({ 1.0f, float(i) / attack, float(frames - 1 - i) / release });
        result[size_t(i)] = sample * envelope;
        phase += step;
        if (phase >= table.size()) {
            phase -= table.size();
        }
    }
    return result;
}
}
