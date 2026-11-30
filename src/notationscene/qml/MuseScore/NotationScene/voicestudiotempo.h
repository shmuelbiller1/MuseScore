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

#include <cmath>
#include <map>
#include <set>

#include <QStringList>

#include "engraving/dom/gradualtempochange.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/spannermap.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/tempotimeline.h"

namespace mu::notation::voice {
// Report the score's effective playback tempo, not a dictionary lookup for
// Italian words. A word without an authored speed/factor has no universal BPM.
inline QString tempoChangeReport(const engraving::Score* score)
{
    if (!score || !score->firstMeasure()) {
        return QStringLiteral("Open a written score to inspect its tempo.");
    }
    std::map<int, QStringList> labels;
    std::set<int> ticks;
    for (const engraving::Measure* measure = score->firstMeasure(); measure; measure = measure->nextMeasure()) {
        for (const engraving::Segment* segment = measure->first(); segment; segment = segment->next()) {
            for (const engraving::EngravingItem* item : segment->annotations()) {
                if (!item->isTempoText()) {
                    continue;
                }
                const auto* tempo = engraving::toTempoText(item);
                const int tick = segment->tick().ticks();
                QString text = tempo->plainText().toQString();
                if (!tempo->playTempoText()) {
                    text += QStringLiteral(" (playback off)");
                }
                labels[tick].append(text);
                ticks.insert(tick);
            }
        }
    }
    for (const auto& entry : score->spannerMap().map()) {
        const engraving::Spanner* spanner = entry.second;
        if (!spanner->isGradualTempoChange()) {
            continue;
        }
        const auto* gradual = engraving::toGradualTempoChange(spanner);
        const int start = gradual->tick().ticks();
        const int end = gradual->tick2().ticks();
        QString text = gradual->beginText().toQString();
        if (text.isEmpty()) {
            text = QStringLiteral("Gradual tempo change");
        }
        if (!gradual->playSpanner()) {
            text += QStringLiteral(" (playback off)");
        }
        labels[start].append(text);
        labels[end].append(QStringLiteral("End of %1").arg(text));
        ticks.insert(start);
        ticks.insert(end);
    }

    const auto& timeline = score->tempoTimeline(false); // written score, not expanded repeats
    for (const auto& point : timeline.points()) {
        ticks.insert(point.utick);
    }
    ticks.insert(0);
    QStringList lines;
    lines << QStringLiteral(
        "Effective playback tempo (quarter notes per minute). Words without a chosen speed or factor have no fixed BPM. Gradual changes are sampled at their playback points.");
    const engraving::Measure* measure = score->firstMeasure();
    int measureNumber = 1;
    double previous = -1.0;
    int shown = 0;
    for (int tick : ticks) {
        const double bpm = timeline.tempo(tick).toBPM().val * timeline.tempoMultiplier().val;
        const auto found = labels.find(tick);
        const bool labelled = found != labels.end();
        if (!labelled && previous >= 0.0 && std::abs(bpm - previous) < 0.05) {
            continue;
        }
        while (measure->nextMeasure() && tick >= measure->endTick().ticks()) {
            measure = measure->nextMeasure();
            ++measureNumber;
        }
        const QString name = labelled ? found->second.join(QStringLiteral(" / ")) : QStringLiteral("Playback tempo");
        lines << QStringLiteral("Measure %1, tick %2: %3 — %4 BPM%5")
            .arg(measureNumber).arg(tick).arg(name).arg(bpm, 0, 'f', 1)
            .arg(labelled && previous >= 0.0 && std::abs(bpm - previous) < 0.05
                 ? QStringLiteral(" (unchanged)") : QString());
        previous = bpm;
        if (++shown >= 300) {
            lines << QStringLiteral("More tempo points omitted; shorten the score to inspect them.");
            break;
        }
    }
    return lines.join(QStringLiteral("\n"));
}
}
