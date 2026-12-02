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

#include "notationpaintview.h"

#include "notation/inotationviewstate.h"
#include "notation/inotationelements.h"
#include "notation/inotationinteraction.h"
#include "notation/inotationundostack.h"
#include "notation/inotationselection.h"
#include "project/inotationproject.h"
#include "engraving/dom/page.h"
#include "engraving/dom/system.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/measurebase.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/note.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/score.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/tempotimeline.h"
#include "voicestudioclip.h"
#include "voicestudiodsp.h"
#include "voicestudiodynamics.h"
#include "voicestudiostaffmap.h"
#include "voicestudiotempo.h"
#include "voicestudiomp3.h"
#include "voicestudiovowel.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QHash>
#include <QDateTime>
#include <QCursor>
#include <QMouseEvent>
#include <QTimer>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif
#include <QPainter>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>
#include <map>
#include <limits>

using namespace mu;
using namespace muse::draw;
using namespace mu::notation;

struct NotationPaintView::NativeVoiceIO
{
#ifdef Q_OS_WIN
    HWAVEIN input = nullptr;
    WAVEHDR captureHeader {};
    QByteArray capture;
    HWAVEOUT output = nullptr;
    WAVEHDR playbackHeader {}; // Short recorded-source note preview.
    std::array<WAVEHDR, 2> choirHeaders {}; // Queue the next choir chunk before the current one ends.
    QByteArray playing;
    qsizetype playbackOffset = 44; // PCM data after the WAV header; no temporary export file.
    int playbackRate = 0;
    qint64 startedMs = 0;
    QTimer timer;
#endif
};

NotationPaintView::NotationPaintView(QQuickItem* parent)
    : AbstractNotationPaintView(parent), m_voiceIO(std::make_unique<NativeVoiceIO>())
{
    m_voiceRangeScrollTimer.setInterval(45);
    connect(&m_voiceRangeScrollTimer, &QTimer::timeout, this, [this]() {
        if (!m_voiceRangeDragging || (m_voiceDragPosition - m_voiceDragOrigin).manhattanLength() < 8) {
            return;
        }
        const qreal edge = 36;
        const qreal dx = m_voiceDragPosition.x() < edge ? 14 : m_voiceDragPosition.x() > width() - edge ? -14 : 0;
        const qreal dy = m_voiceDragPosition.y() < edge ? 14 : m_voiceDragPosition.y() > height() - edge ? -14 : 0;
        if ((dx || dy) && moveCanvas(dx, dy)) {
            updateVoiceRangeDrag();
        }
    });
#ifdef Q_OS_WIN
    m_voiceIO->timer.setInterval(200);
    connect(&m_voiceIO->timer, &QTimer::timeout, this, [this]() {
        if (m_voiceIO->output && m_voiceIO->playbackRate > 0) {
            for (WAVEHDR& header : m_voiceIO->choirHeaders) {
                if (header.dwFlags & WHDR_DONE) {
                    waveOutUnprepareHeader(m_voiceIO->output, &header, sizeof(WAVEHDR));
                    header = {};
                }
            }
            while (m_voiceIO->playbackOffset < m_voiceIO->playing.size() && queueVoicePlaybackChunk()) {
                // Both headers can be queued; the Windows device joins them without polling gaps.
            }
            bool queued = false;
            bool freeHeader = false;
            for (const WAVEHDR& header : m_voiceIO->choirHeaders) {
                queued |= (header.dwFlags & WHDR_PREPARED) != 0;
                freeHeader |= (header.dwFlags & WHDR_PREPARED) == 0;
            }
            const bool truncated = freeHeader && m_voiceIO->playbackOffset < m_voiceIO->playing.size();
            if (!queued || truncated) {
                closeVoicePlayback();
                if (truncated) {
                    emit voicePlaybackFailed(QStringLiteral("Choir playback stopped early; export a WAV instead."));
                }
            }
        } else if (m_voiceIO->output && (m_voiceIO->playbackHeader.dwFlags & WHDR_DONE)) {
            closeVoicePlayback();
        }
        if (voiceRecording() && QDateTime::currentMSecsSinceEpoch() - m_voiceIO->startedMs >= 240000) {
            stopVoiceRecording();
        }
    });
#endif
}

NotationPaintView::~NotationPaintView()
{
    discardVoiceRecording();
    closeVoicePlayback();
}

void NotationPaintView::onLoadNotation(INotationPtr notation)
{
    m_isLocalMatrixUpdate = true;
    setMatrix(notation->viewState()->matrix());
    m_isLocalMatrixUpdate = false;

    notation->viewState()->matrixChanged().onReceive(this, [this](const Transform& matrix, NotationPaintView* sender) {
        if (sender != this) {
            m_isLocalMatrixUpdate = true;
            setMatrix(matrix);
            m_isLocalMatrixUpdate = false;
        }
    });

    AbstractNotationPaintView::onLoadNotation(notation);
    m_voiceStudioProject = studioProjectSession()->project();
    if (m_voiceStudioProject) {
        m_voiceStudioProject->voiceStudioDataChanged().onNotify(this, [this]() { refreshVoiceStudio(); });
    }
    refreshVoiceStudio();
    notation->interaction()->selectionChanged().onNotify(this, [this]() {
        emit voiceStudioSelectionChanged();
        emit scoreTempoChanged();
    });
    notation->undoStack()->stackChanged().onNotify(this, [this]() {
        emit scoreTempoChanged();
        emit voiceStudioStaffCountChanged(); // Structural edits and undo/redo may change staff count.
    });
    emit scoreTempoChanged();
    emit voiceStudioStaffCountChanged();
}

void NotationPaintView::onUnloadNotation(INotationPtr notation)
{
    setVoiceRangeDragMode(false);
    m_voiceStartEndpoint = {};
    m_voiceStartStaff = -1;
    discardVoiceRecording();
    closeVoicePlayback();
    notation->undoStack()->stackChanged().disconnect(this);
    AbstractNotationPaintView::onUnloadNotation(notation);

    notation->viewState()->matrixChanged().disconnect(this);
    if (m_voiceStudioProject) {
        m_voiceStudioProject->voiceStudioDataChanged().disconnect(this);
        m_voiceStudioProject.reset();
    }
    m_voiceStudioCopy = false;
    m_voiceWav.clear();
    m_voicePeaks.clear();
    m_voiceSliceValid.clear();
    emit voiceStudioChanged();
    emit scoreTempoChanged();
    emit voiceStudioStaffCountChanged();
}

void NotationPaintView::initZoomAndPosition()
{
    if (notation() && !notation()->viewState()->isMatrixInited()) {
        inputController()->initZoom();
        inputController()->initCanvasPos();
    }
}

void NotationPaintView::onMatrixChanged(const Transform& oldMatrix, const Transform& newMatrix, bool overrideZoomType)
{
    AbstractNotationPaintView::onMatrixChanged(oldMatrix, newMatrix, overrideZoomType);

    if (!m_isLocalMatrixUpdate && notation()) {
        notation()->viewState()->setMatrix(newMatrix, this);

        if (overrideZoomType) {
            notation()->viewState()->setZoomType(ZoomType::Percentage);
        }
    }
}

bool NotationPaintView::voiceStudioCopy() const
{
    return m_voiceStudioCopy;
}

QString NotationPaintView::voiceStudioCopyPath() const
{
    return m_voiceStudioCopy && studioProjectSession()->project()
           ? studioProjectSession()->project()->path().toQString() : QString();
}

bool NotationPaintView::voiceStudioHasAudio() const
{
    return !m_voicePeaks.isEmpty();
}

bool NotationPaintView::voiceStudioMp3Available() const
{
#ifdef MUE_VOICE_STUDIO_MP3
    return true;
#else
    return false;
#endif
}

int NotationPaintView::voiceStudioAudioLengthMs() const
{
    return m_voiceSampleRate > 0 ? int(qint64(m_voiceFrames) * 1000 / m_voiceSampleRate) : 0;
}

int NotationPaintView::voiceStudioStaffCount() const
{
    return notation() && notation()->elements()->msScore() ? int(notation()->elements()->msScore()->nstaves()) : 0;
}

QVariantMap NotationPaintView::selectedScoreTempo() const
{
    if (!notation() || !notation()->elements()->msScore()) {
        return {};
    }
    const auto selection = notation()->interaction()->selection();
    const engraving::EngravingItem* selected = selection->element();
    int tick = -1;
    if (selected) {
        tick = selected->tick().ticks();
    } else if (selection->isRange()) {
        tick = selection->range()->startTick().ticks();
    }
    if (tick < 0) {
        return {};
    }
    const engraving::Score* score = notation()->elements()->msScore();
    QVariantMap result;
    const auto& timeline = score->tempoTimeline(false);
    result.insert("bpm", timeline.tempo(tick).toBPM().val * timeline.tempoMultiplier().val);
    if (selected && selected->isTempoText()) {
        const auto* tempo = engraving::toTempoText(selected);
        result.insert("marking", tempo->plainText().toQString());
        result.insert("relative", tempo->isRelative());
        result.insert("percent", int(std::round(tempo->relativeValue() * 100)));
        result.insert("playbackOff", !tempo->playTempoText());
    }
    return result;
}

QString NotationPaintView::scoreTempoChangeReport() const
{
    return voice::tempoChangeReport(notation() && notation()->elements()
                                    ? notation()->elements()->msScore() : nullptr);
}

QString NotationPaintView::setSelectedRelativeTempoPercent(int percent)
{
    if (!notation() || !notation()->elements()->msScore() || percent < 25 || percent > 400) {
        return QStringLiteral("Choose a relative tempo from 25% to 400%.");
    }
    auto* item = notation()->interaction()->selection()->element();
    if (!item || !item->isTempoText() || !engraving::toTempoText(item)->isRelative()) {
        return QStringLiteral("Select a relative tempo marking such as Con moto first.");
    }
    auto* tempo = engraving::toTempoText(item);
    if (!tempo->playTempoText()) {
        return QStringLiteral("Enable playback for this tempo marking in Properties first.");
    }
    if (std::abs(tempo->relativeValue() * 100 - percent) < 0.01) {
        return {};
    }
    notation()->undoStack()->prepareChanges(muse::TranslatableString("undoableAction", "Set relative tempo"));
    item->undoChangeProperty(engraving::Pid::TEMPO_CHANGE_FACTOR, double(percent) / 100,
                             engraving::PropertyFlags::NOSTYLE);
    notation()->undoStack()->commitChanges();
    emit scoreTempoChanged();
    return {};
}

QVariantList NotationPaintView::voiceStudioSuggestedStaves() const
{
    if (!notation() || !notation()->elements()->msScore()) {
        return {};
    }
    const engraving::Score* score = notation()->elements()->msScore();
    QStringList names;
    for (size_t index = 0; index < score->nstaves(); ++index) {
        const engraving::Staff* staff = score->staff(index);
        names.append(staff ? staff->partName().toQString() : QString());
    }
    return voice::suggestChoirStaves(names);
}

QString NotationPaintView::voiceStudioStaffName(int staffNumber) const
{
    if (!notation() || !notation()->elements()->msScore() || staffNumber < 1
        || staffNumber > voiceStudioStaffCount()) {
        return {};
    }
    const engraving::Staff* staff = notation()->elements()->msScore()->staff(size_t(staffNumber - 1));
    return staff ? staff->partName().toQString() : QString();
}

int NotationPaintView::voiceStudioMeasureCount() const
{
    if (!notation() || !notation()->elements()->msScore()) {
        return 0;
    }
    int count = 0;
    for (const auto* measure = notation()->elements()->msScore()->firstMeasure(); measure; measure = measure->nextMeasure()) {
        ++count;
    }
    return count;
}

QVariantMap NotationPaintView::voiceStudioSelectedMeasure(bool useEnd) const
{
    if (!m_voiceStudioCopy || !notation() || !notation()->elements()->msScore()) {
        return {};
    }
    const auto selection = notation()->interaction()->selection();
    int tick = -1;
    int staff = -1;
    if (selection->isRange()) {
        tick = useEnd ? selection->range()->endTick().ticks() - 1 : selection->range()->startTick().ticks();
        staff = int(selection->range()->startStaffIndex());
    } else {
        const auto notes = selection->notes();
        if (notes.size() == 1 && notes.front()->chord()) {
            tick = notes.front()->chord()->tick().ticks();
            staff = int(notes.front()->track()) / 4;
        } else {
            const auto* element = selection->element();
            if (!element || !element->isChordRest()) {
                return {};
            }
            tick = element->tick().ticks();
            staff = int(element->staffIdx());
        }
    }
    int number = 1;
    for (const auto* measure = notation()->elements()->msScore()->firstMeasure(); measure;
         measure = measure->nextMeasure(), ++number) {
        if (tick >= measure->tick().ticks() && tick < (measure->tick() + measure->ticks()).ticks()) {
            QVariantMap result;
            result.insert("measure", number);
            result.insert("staff", staff + 1);
            return result;
        }
    }
    return {};
}

QString NotationPaintView::selectVoiceStudioRange(int staffNumber, int firstMeasure, int lastMeasure)
{
    if (!m_voiceStudioCopy || !notation() || !notation()->elements()->msScore()
        || staffNumber < 1 || staffNumber > voiceStudioStaffCount()
        || firstMeasure < 1 || lastMeasure < firstMeasure || lastMeasure > 10000) {
        return QStringLiteral("Choose an existing source staff and a first/last measure in score order.");
    }
    engraving::Measure* first = nullptr;
    engraving::Measure* last = nullptr;
    int number = 1;
    for (auto* measure = notation()->elements()->msScore()->firstMeasure(); measure && number <= lastMeasure;
         measure = measure->nextMeasure(), ++number) {
        if (number == firstMeasure) {
            first = measure;
        }
        if (number == lastMeasure) {
            last = measure;
        }
    }
    if (!first || !last) {
        return QStringLiteral("The selected measure number exceeds the end of this score.");
    }
    auto interaction = notation()->interaction();
    interaction->clearSelection();
    const int staffIndex = staffNumber - 1;
    if (!interaction->select({ first }, SelectType::RANGE, staffIndex)
        || (last != first && !interaction->select({ last }, SelectType::RANGE, staffIndex))
        || !interaction->selection()->isRange() || !interaction->selection()->canCopy()) {
        interaction->clearSelection();
        return QStringLiteral("Could not select this complete written range; check for incomplete tuplets or tremolos.");
    }
    scheduleRedraw();
    return {};
}

QString NotationPaintView::copyVoiceStudioRange()
{
    if (!m_voiceStudioCopy || !notation()) {
        return QStringLiteral("Open an editable Voice Studio score copy first.");
    }
    auto interaction = notation()->interaction();
    const auto selection = interaction->selection();
    if (!selection->isRange() || !selection->canCopy()
        || selection->range()->endStaffIndex() != selection->range()->startStaffIndex() + 1) {
        return QStringLiteral("Select a complete range on one written staff before copying.");
    }
    interaction->copySelection(); // Native MuseScore notation clipboard; no audio tags.
    return {};
}

static engraving::ChordRest* selectedVoiceChordRest(const INotationSelectionPtr& selection)
{
    if (selection->isRange()) {
        return nullptr;
    }
    const auto notes = selection->notes();
    if (notes.size() == 1 && notes.front()->chord()) {
        return notes.front()->chord();
    }
    auto* element = selection->element();
    return element && element->isChordRest() ? engraving::toChordRest(element) : nullptr;
}

QString NotationPaintView::selectVoiceNoteSpan(voice_range::Endpoint start, voice_range::Endpoint end, bool requireCopyable)
{
    if (!m_voiceStudioCopy || !notation() || !notation()->elements()->msScore()
        || start.track < 0 || end.track < 0 || start.track / 4 != end.track / 4
        || start.track / 4 >= voiceStudioStaffCount()) {
        return QStringLiteral("Open a Voice Studio copy and select notes on one written staff.");
    }
    auto* score = notation()->elements()->msScore();
    if (end.tick < start.tick) {
        std::swap(start, end);
    }
    auto* first = voice_range::chordRestAt(score, start);
    auto* last = voice_range::chordRestAt(score, end);
    if (!first || !last) {
        return QStringLiteral("A selected note or rest is no longer present in this score.");
    }
    const int staff = start.track / 4;
    auto interaction = notation()->interaction();
    interaction->clearSelection();
    if (!interaction->select({ first }, SelectType::RANGE, staff)
        || (first != last && !interaction->select({ last }, SelectType::RANGE, staff))
        || !interaction->selection()->isRange() || (requireCopyable && !interaction->selection()->canCopy())) {
        interaction->clearSelection();
        return QStringLiteral("This exact range cannot be copied; include complete tuplets or tremolos.");
    }
    scheduleRedraw();
    return {};
}

QString NotationPaintView::markVoiceNoteRangeStart()
{
    if (!m_voiceStudioCopy || !notation()) {
        return QStringLiteral("Open an editable Voice Studio score copy first.");
    }
    auto* note = selectedVoiceChordRest(notation()->interaction()->selection());
    if (!note) {
        return QStringLiteral("Click exactly one starting note or rest on the source staff first.");
    }
    m_voiceStartEndpoint = { note->tick().ticks(), int(note->track()) };
    m_voiceStartStaff = int(note->staffIdx());
    return {};
}

QString NotationPaintView::selectVoiceNoteThroughSelection()
{
    if (!m_voiceStudioCopy || !notation() || m_voiceStartEndpoint.tick < 0) {
        return QStringLiteral("Mark the starting note or rest first.");
    }
    auto* note = selectedVoiceChordRest(notation()->interaction()->selection());
    if (!note || int(note->staffIdx()) != m_voiceStartStaff) {
        return QStringLiteral("Click an ending note or rest on the same source staff.");
    }
    return selectVoiceNoteSpan(m_voiceStartEndpoint, { note->tick().ticks(), int(note->track()) });
}

bool NotationPaintView::voiceRangeDragMode() const
{
    return m_voiceRangeDragMode;
}

void NotationPaintView::setVoiceRangeDragMode(bool enabled)
{
    enabled = enabled && m_voiceStudioCopy && notation();
    if (m_voiceRangeDragMode == enabled) {
        return;
    }
    m_voiceRangeDragMode = enabled;
    m_voiceRangeDragging = false;
    m_voiceLastEndpoint = {};
    m_voiceRangeScrollTimer.stop();
    setCursor(enabled ? QCursor(Qt::CrossCursor) : QCursor());
    emit voiceRangeDragModeChanged();
}

bool NotationPaintView::voiceNoteAt(const QPointF& pos, bool nearest, int staffOnly, voice_range::Endpoint& endpoint) const
{
    if (!notation() || !notation()->elements()->msScore()
        || (nearest && (staffOnly < 0 || staffOnly >= voiceStudioStaffCount()))) {
        return false;
    }
    if (!nearest) {
        const auto hits = notation()->interaction()->hitElements(toLogical(pos), float(7 / currentScaling()));
        for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
            auto* item = *it;
            if (item->isNote()) {
                item = engraving::toNote(item)->chord();
            }
            if (item->isChordRest() && (staffOnly < 0 || int(item->staffIdx()) == staffOnly)) {
                endpoint = { item->tick().ticks(), int(item->track()) };
                return true;
            }
        }
        return false;
    }
    double bestDistance = std::numeric_limits<double>::max();
    const QRectF viewport(-48, -48, width() + 96, height() + 96);
    for (const auto* page : notation()->elements()->pages()) {
        for (const auto* system : page->systems()) {
            if (!fromLogical(system->canvasBoundingRect()).toQRectF().intersects(viewport)) {
                continue;
            }
            for (const auto* base : system->measures()) {
                if (!base->isMeasure()) {
                    continue;
                }
                const auto* measure = engraving::toMeasure(base);
                for (const auto* segment = measure->first(engraving::SegmentType::ChordRest);
                     segment; segment = segment->next(engraving::SegmentType::ChordRest)) {
                    for (int v = 0; v < 4; ++v) {
                        const auto* item = segment->element(staffOnly * 4 + v);
                        if (!item || !item->isChordRest()) {
                            continue;
                        }
                        const QPointF center = fromLogical(item->canvasBoundingRect()).toQRectF().center();
                        const double dx = center.x() - pos.x();
                        const double dy = center.y() - pos.y();
                        const double distance = dx * dx + dy * dy;
                        if (distance < bestDistance) {
                            bestDistance = distance;
                            endpoint = { item->tick().ticks(), int(item->track()) };
                        }
                    }
                }
            }
        }
    }
    return bestDistance < std::numeric_limits<double>::max();
}

void NotationPaintView::updateVoiceRangeDrag()
{
    if (!m_voiceRangeDragging || m_voiceStartStaff < 0) {
        return;
    }
    voice_range::Endpoint end;
    if (voiceNoteAt(m_voiceDragPosition, true, m_voiceStartStaff, end)
        && (end.tick != m_voiceLastEndpoint.tick || end.track != m_voiceLastEndpoint.track)) {
        if (selectVoiceNoteSpan(m_voiceStartEndpoint, end, false).isEmpty()) {
            m_voiceLastEndpoint = end;
        }
    }
}

void NotationPaintView::mousePressEvent(QMouseEvent* event)
{
    if (!m_voiceRangeDragMode || event->button() != Qt::LeftButton) {
        AbstractNotationPaintView::mousePressEvent(event);
        return;
    }
    forceFocusIn();
    voice_range::Endpoint start;
    if (voiceNoteAt(event->position(), false, -1, start)) {
        m_voiceStartEndpoint = start;
        m_voiceStartStaff = start.track / 4;
        m_voiceLastEndpoint = start;
        m_voiceDragPosition = event->position();
        m_voiceDragOrigin = event->position();
        m_voiceRangeDragging = selectVoiceNoteSpan(start, start, false).isEmpty();
        if (m_voiceRangeDragging) {
            m_voiceRangeScrollTimer.start();
        }
    }
    event->accept(); // Never drag a note or the canvas in explicit range mode.
}

void NotationPaintView::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_voiceRangeDragMode) {
        AbstractNotationPaintView::mouseMoveEvent(event);
        return;
    }
    if (m_voiceRangeDragging) {
        m_voiceDragPosition = event->position();
        updateVoiceRangeDrag();
    }
    event->accept();
}

void NotationPaintView::mouseReleaseEvent(QMouseEvent* event)
{
    if (!m_voiceRangeDragMode || event->button() != Qt::LeftButton) {
        AbstractNotationPaintView::mouseReleaseEvent(event);
        return;
    }
    if (m_voiceRangeDragging) {
        m_voiceDragPosition = event->position();
        updateVoiceRangeDrag();
        setVoiceRangeDragMode(false); // Restore ordinary notation editing after one gesture.
    }
    event->accept();
}

void NotationPaintView::mouseUngrabEvent()
{
    // Window switches and cancelled grabs must not leave the scroll timer
    // moving the score without a held mouse button.
    if (m_voiceRangeDragMode) {
        setVoiceRangeDragMode(false);
    }
    QQuickPaintedItem::mouseUngrabEvent();
}

QVariantMap NotationPaintView::selectedVoiceClip() const
{
    QVariantMap result;
    if (!m_voiceStudioCopy || !notation() || !studioProjectSession()->project()) {
        return result;
    }
    const auto notes = notation()->interaction()->selection()->notes();
    if (notes.size() != 1 || !notes.front()->chord()) {
        return result;
    }
    const auto* note = notes.front();
    const auto* chord = note->chord();
    const auto& chordNotes = chord->notes();
    const auto found = std::find(chordNotes.begin(), chordNotes.end(), note);
    if (found == chordNotes.end()) {
        return result;
    }
    const int tick = chord->tick().ticks();
    const int track = int(note->track());
    const int noteIndex = int(std::distance(chordNotes.begin(), found));
    result.insert("tick", tick);
    result.insert("track", track);
    result.insert("noteIndex", noteIndex);
    result.insert("writtenPitch", note->pitch());
    result.insert("tempoBpm", notation()->elements()->msScore()->tempoTimeline(false).tempo(tick).toBPM().val);
    result.insert("outputPitch", note->pitch());
    result.insert("scoreOffsetTicks", 0);
    result.insert("stretchPercent", 100);
    static const char* names[] = { "C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B" };
    result.insert("writtenName", QString::fromUtf8(names[note->pitch() % 12]) + QString::number(note->pitch() / 12 - 1));
    const QJsonArray clips
        = QJsonDocument::fromJson(studioProjectSession()->project()->voiceStudioSession()).object().value("clips").toArray();
    for (const auto& item : clips) {
        const QJsonObject clip = item.toObject();
        if (clip.value("tick").toInt(-1) == tick && clip.value("track").toInt(-1) == track
            && clip.value("noteIndex").toInt(-1) == noteIndex) {
            result.insert("tagged", true);
            result.insert("sourceStartMs", clip.value("sourceStartMs").toInt());
            result.insert("sourceEndMs", clip.value("sourceEndMs").toInt());
            result.insert("scoreOffsetTicks", clip.value("scoreOffsetTicks").toInt());
            result.insert("stretchPercent", int(std::round(clip.value("stretch").toDouble(1) * 100)));
            result.insert("outputPitch", clip.value("outputPitch").toInt(note->pitch()));
            break;
        }
    }
    return result;
}

QString NotationPaintView::updateSelectedVoiceClip(int offsetTicks, int stretchPercent, int outputPitch)
{
    const QVariantMap selected = selectedVoiceClip();
    if (!selected.value("tagged").toBool() || offsetTicks < -9600 || offsetTicks > 9600
        || stretchPercent < 40 || stretchPercent > 250 || outputPitch < 0 || outputPitch > 127) {
        return QStringLiteral("Tag one selected note first; use offset ±9600 ticks, stretch 40–250%, and MIDI pitch 0–127.");
    }
    if (voice::clipStartsBeforePlayback(selected.value("tick").toInt(), offsetTicks)) {
        return QStringLiteral("This offset moves the note before the score starts; reduce the negative offset.");
    }
    const auto project = studioProjectSession()->project();
    QJsonObject root = QJsonDocument::fromJson(project->voiceStudioSession()).object();
    QJsonArray clips = root.value("clips").toArray();
    for (int i = 0; i < clips.size(); ++i) {
        QJsonObject clip = clips.at(i).toObject();
        if (clip.value("tick").toInt(-1) != selected.value("tick").toInt()
            || clip.value("track").toInt(-1) != selected.value("track").toInt()
            || clip.value("noteIndex").toInt(-1) != selected.value("noteIndex").toInt()) {
            continue;
        }
        clip.insert("scoreOffsetTicks", offsetTicks);
        clip.insert("stretch", stretchPercent / 100.0);
        clip.insert("outputPitch", outputPitch);
        clips.replace(i, clip);
        root.insert("clips", clips);
        if (!project->setVoiceStudioData(QJsonDocument(root).toJson(QJsonDocument::Compact), project->voiceStudioSource())) {
            return QStringLiteral("Could not save this clip edit to the score copy.");
        }
        emit voiceStudioSelectionChanged();
        scheduleRedraw();
        return {};
    }
    return QStringLiteral("The selected note's tag was not found.");
}

QString NotationPaintView::tagVoiceNote(int sourceStartMs, int sourceEndMs)
{
    if (!voiceStudioHasAudio() || sourceStartMs < 0 || sourceEndMs <= sourceStartMs
        || sourceEndMs > voiceStudioAudioLengthMs() || !notation() || !studioProjectSession()->project()) {
        return QStringLiteral("Select a valid source interval in the imported recording.");
    }
    const auto selection = notation()->interaction()->selection();
    const auto notes = selection->notes();
    if (notes.size() != 1) {
        return QStringLiteral("Select exactly one written note before tagging this slice.");
    }
    const auto* note = notes.front();
    const auto* chord = note->chord();
    if (!chord) {
        return QStringLiteral("Select a pitched note, not a rest.");
    }
    const auto& chordNotes = chord->notes();
    const auto found = std::find(chordNotes.begin(), chordNotes.end(), note);
    if (found == chordNotes.end()) {
        return QStringLiteral("The selected note is no longer in the score.");
    }
    const auto project = studioProjectSession()->project();
    QJsonObject root = QJsonDocument::fromJson(project->voiceStudioSession()).object();
    if (root.value("version").toInt() != 1) {
        return QStringLiteral("Unsupported Voice Studio session version.");
    }
    QJsonArray clips = root.value("clips").toArray();
    const int tick = chord->tick().ticks();
    const int track = int(note->track());
    const int noteIndex = int(std::distance(chordNotes.begin(), found));
    for (int i = clips.size() - 1; i >= 0; --i) {
        const QJsonObject existing = clips.at(i).toObject();
        if (existing.value("tick").toInt(-1) == tick && existing.value("track").toInt(-1) == track
            && existing.value("noteIndex").toInt(-1) == noteIndex) {
            clips.removeAt(i);
        }
    }
    if (clips.size() >= 1024) {
        return QStringLiteral("This score has too many source tags; use a shorter section.");
    }
    QJsonObject clip;
    clip.insert("tick", tick);
    clip.insert("track", track);
    clip.insert("noteIndex", noteIndex);
    clip.insert("writtenPitch", note->pitch());
    clip.insert("sourceStartMs", sourceStartMs);
    clip.insert("sourceEndMs", sourceEndMs);
    clip.insert("scoreOffsetTicks", 0);
    clip.insert("durationTicks", chord->actualTicks().ticks());
    clip.insert("stretch", 1.0);
    clips.append(clip);
    root.insert("clips", clips);
    if (!project->setVoiceStudioData(QJsonDocument(root).toJson(QJsonDocument::Compact), project->voiceStudioSource())) {
        return QStringLiteral("Could not save this note tag in the score copy.");
    }
    emit voiceStudioSelectionChanged();
    scheduleRedraw();
    return {};
}

void NotationPaintView::refreshVoiceStudio(const QByteArray& sourceOverride)
{
    const auto project = studioProjectSession()->project();
    m_voiceStudioCopy = project && QJsonDocument::fromJson(project->voiceStudioSession()).object().value("version").toInt() == 1;
    const QByteArray nextWav
        = m_voiceStudioCopy ? (sourceOverride.isEmpty() ? project->voiceStudioSource() : sourceOverride) : QByteArray();
    if (nextWav == m_voiceWav && !m_voiceSamples.empty()) {
        emit voiceStudioChanged();
        scheduleRedraw();
        return;
    }
    m_voiceWav = nextWav;
    m_voiceSliceValid.clear();
    m_voicePeaks.clear();
    m_voiceSamples.clear();
    m_voiceFrames = 0;
    m_voiceSampleRate = 0;
    m_processingRate = 0;
    if (!m_voiceWav.isEmpty()) {
        const QByteArray source = m_voiceWav;
        m_voiceWav.clear();
        // Reuse the same validation path for reopened embedded sources.
        if (source.size() <= 64 * 1024 * 1024 && source.mid(0, 4) == "RIFF" && source.mid(8, 4) == "WAVE") {
            int channels = 0;
            int dataOffset = 0;
            int dataSize = 0;
            for (qsizetype offset = 12; offset + 8 <= source.size();) {
                const auto* chunk = reinterpret_cast<const uchar*>(source.constData() + offset);
                const quint32 length = qFromLittleEndian<quint32>(chunk + 4);
                offset += 8;
                if (length > source.size() - offset) {
                    break;
                }
                if (source.mid(offset - 8, 4) == "fmt " && length >= 16
                    && qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(source.constData() + offset)) == 1
                    && qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(source.constData() + offset + 14)) == 16) {
                    channels = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(source.constData() + offset + 2));
                    m_voiceSampleRate = int(qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(source.constData() + offset + 4)));
                } else if (source.mid(offset - 8, 4) == "data") {
                    dataOffset = int(offset);
                    dataSize = int(length);
                }
                offset += length + (length & 1);
            }
            if ((channels == 1 || channels == 2) && m_voiceSampleRate >= 8000 && m_voiceSampleRate <= 192000
                && dataSize >= channels * 2 && qint64(dataSize) <= qint64(m_voiceSampleRate) * channels * 2 * 240) {
                m_voiceFrames = dataSize / (channels * 2);
                m_processingRate = std::min(m_voiceSampleRate, 48000);
                const int bins = std::min(m_voiceFrames, 4096);
                m_voicePeaks.fill(0.0f, bins);
                const auto* samples = reinterpret_cast<const uchar*>(source.constData() + dataOffset);
                for (int frame = 0; frame < m_voiceFrames; ++frame) {
                    float peak = 0.0f;
                    for (int ch = 0; ch < channels; ++ch) {
                        const int value = qFromLittleEndian<qint16>(samples + (frame * channels + ch) * 2);
                        peak = std::max(peak, std::abs(float(value) / 32768.0f));
                    }
                    const int bin = int(qint64(frame) * bins / m_voiceFrames);
                    m_voicePeaks[bin] = std::max(m_voicePeaks[bin], peak);
                }
                const int count = int(qint64(m_voiceFrames) * m_processingRate / m_voiceSampleRate);
                m_voiceSamples.resize(count);
                for (int i = 0; i < count; ++i) {
                    const int frame = int(qint64(i) * m_voiceSampleRate / m_processingRate);
                    float mono = 0;
                    for (int ch = 0; ch < channels; ++ch) {
                        mono += qFromLittleEndian<qint16>(samples + (frame * channels + ch) * 2) / (32768.0f * channels);
                    }
                    m_voiceSamples[i] = mono;
                }
                m_voiceWav = source;
            }
        }
    }
    emit voiceStudioChanged();
    scheduleRedraw();
}

QString NotationPaintView::importVoiceStudioWav(const QUrl& url)
{
    if (!m_voiceStudioCopy || !url.isLocalFile() || !studioProjectSession()->project()) {
        return QStringLiteral("Open a Voice Studio score copy and choose a local WAV file.");
    }
    const auto project = studioProjectSession()->project();
    if (!QJsonDocument::fromJson(project->voiceStudioSession()).object().value("clips").toArray().isEmpty()) {
        return QStringLiteral("This score already has note tags; replacing the source would invalidate them.");
    }
    QFile file(url.toLocalFile());
    if (file.size() > 64 * 1024 * 1024 || !file.open(QIODevice::ReadOnly)) {
        return QStringLiteral("The recording must be a readable WAV smaller than 64 MB.");
    }
    const QByteArray source = file.read(64 * 1024 * 1024 + 1);
    if (source.size() > 64 * 1024 * 1024) {
        return QStringLiteral("The recording must be smaller than 64 MB.");
    }
    // Reject unsupported formats before changing the score's embedded data.
    // The existing session JSON is retained, so score edits and clips survive.
    refreshVoiceStudio(source);
    if (m_voicePeaks.isEmpty()) {
        refreshVoiceStudio();
        return QStringLiteral("Use uncompressed 16-bit mono/stereo RIFF WAV, at most four minutes long.");
    }
    if (!project->setVoiceStudioData(project->voiceStudioSession(), source)) {
        return QStringLiteral("Could not store the recording inside the score copy.");
    }
    refreshVoiceStudio();
    return {};
}

void NotationPaintView::paint(QPainter* painter)
{
    painter->save();
    AbstractNotationPaintView::paint(painter);
    painter->restore();
    if (m_voiceStudioCopy) {
        if (!m_voicePeaks.isEmpty()) {
            paintVoiceWaveform(painter);
        }
        paintVoiceProblems(painter);
    }
}

void NotationPaintView::paintVoiceWaveform(QPainter* painter)
{
    if (!notation() || !notation()->elements()->msScore()) {
        return;
    }
    const auto& pages = notation()->elements()->pages();
    if (pages.empty() || m_voiceSampleRate <= 0) {
        return;
    }
    // Unexpanded score time: rests and tempo changes follow the written
    // notation. Repeats still need separate take/playback mapping.
    const auto& timeline = notation()->elements()->msScore()->tempoTimeline(false);
    const double sourceDuration = double(m_voiceFrames) / m_voiceSampleRate;
    const QJsonArray clips
        = QJsonDocument::fromJson(studioProjectSession()->project()->voiceStudioSession()).object().value("clips").toArray();
    painter->save();
    painter->setPen(QPen(QColor(34, 130, 186, 180), 1));
    for (const auto* page : pages) {
        for (const auto* system : page->systems()) {
            if (!system->firstMeasure()) {
                continue;
            }
            const auto bounds = system->canvasBoundingRect();
            const auto viewBounds = fromLogical(muse::RectF(bounds.left(), bounds.top(), bounds.width(), bounds.height() + 28));
            if (!viewBounds.toQRectF().intersects(QRectF(0, 0, width(), height()))) {
                continue;
            }
            const double startTick = system->firstMeasure()->tick().ticks();
            const double endTick = system->endTick().ticks();
            if (endTick <= startTick) {
                continue;
            }
            const double left = bounds.left() + system->leftMargin();
            const double right = bounds.right();
            const double centerY = bounds.bottom() + 14;
            // Engraving spacing is not linear in ticks. Use the *actual*
            // chord/rest segment coordinates, rebuilt on each score relayout.
            std::vector<std::pair<double, double> > anchors { { left, startTick } };
            for (const auto* measureBase : system->measures()) {
                if (!measureBase->isMeasure()) {
                    continue;
                }
                const auto* measure = engraving::toMeasure(measureBase);
                for (const auto* segment = measure->first(engraving::SegmentType::ChordRest);
                     segment; segment = segment->next(engraving::SegmentType::ChordRest)) {
                    const double x = segment->canvasX();
                    if (x > left && x < right) {
                        anchors.emplace_back(x, segment->tick().ticks());
                    }
                }
            }
            anchors.emplace_back(right, endTick);
            std::sort(anchors.begin(), anchors.end());
            const auto positionForTick = [&anchors, left, right, startTick, endTick](double tick) {
                if (tick <= startTick) {
                    return left;
                }
                if (tick >= endTick) {
                    return right;
                }
                for (size_t i = 1; i < anchors.size(); ++i) {
                    if (tick > anchors[i].second && i + 1 < anchors.size()) {
                        continue;
                    }
                    const double dt = anchors[i].second - anchors[i - 1].second;
                    return dt > 0 ? anchors[i - 1].first + (anchors[i].first - anchors[i - 1].first)
                           * (tick - anchors[i - 1].second) / dt : anchors[i].first;
                }
                return right;
            };
            const int columns = std::max(1, std::min(1024, int(right - left)));
            for (int column = 0; column < columns; ++column) {
                const double x = left + (right - left) * column / columns;
                const auto later = std::lower_bound(anchors.begin(), anchors.end(), x,
                                                    [](const auto& anchor, double position) { return anchor.first < position; });
                if (later == anchors.begin() || later == anchors.end()) {
                    continue;
                }
                const auto& earlier = *std::prev(later);
                const double width = later->first - earlier.first;
                const double scoreTick = width > 0 ? earlier.second + (later->second - earlier.second)
                                         * (x - earlier.first) / width : earlier.second;
                const double seconds = timeline.utick2utime(int(scoreTick));
                if (seconds < 0 || seconds >= sourceDuration) {
                    continue;
                }
                const int bin = std::clamp(int(seconds / sourceDuration * m_voicePeaks.size()), 0,
                                           int(m_voicePeaks.size()) - 1);
                const double amplitude = 12 * m_voicePeaks.at(bin);
                const auto top = fromLogical(muse::PointF(x, centerY - amplitude));
                const auto bottom = fromLogical(muse::PointF(x, centerY + amplitude));
                painter->drawLine(QPointF(top.x(), top.y()), QPointF(bottom.x(), bottom.y()));
            }
            for (const auto& value : clips) {
                const QJsonObject clip = value.toObject();
                const double tick = clip.value("tick").toInt(-1) + clip.value("scoreOffsetTicks").toInt();
                const double length = clip.value("durationTicks").toInt(480) * clip.value("stretch").toDouble(1);
                if (tick >= endTick || tick + length <= startTick || length <= 0) {
                    continue;
                }
                const double x1 = positionForTick(std::max(tick, startTick));
                const double x2 = positionForTick(std::min(tick + length, endTick));
                if (x2 <= x1) {
                    continue;
                }
                const double startFraction = (std::max(tick, startTick) - tick) / length;
                const double visibleFraction = (std::min(tick + length, endTick) - std::max(tick, startTick)) / length;
                const int beginMs = clip.value("sourceStartMs").toInt();
                const int endMs = clip.value("sourceEndMs").toInt();
                painter->setPen(QPen(QColor(235, 100, 55), 2));
                for (int col = 0; col <= std::min(1024, int(x2 - x1)); ++col) {
                    const double x = x1 + col;
                    const double fraction = startFraction + visibleFraction * (x - x1) / (x2 - x1);
                    const double sourceMs = beginMs + (endMs - beginMs) * fraction;
                    const int bin = std::clamp(int(sourceMs / (sourceDuration * 1000) * m_voicePeaks.size()), 0,
                                               int(m_voicePeaks.size()) - 1);
                    const double amplitude = 12 * m_voicePeaks.at(bin);
                    const auto top = fromLogical(muse::PointF(x, centerY - amplitude));
                    const auto bottom = fromLogical(muse::PointF(x, centerY + amplitude));
                    painter->drawLine(QPointF(top.x(), top.y()), QPointF(bottom.x(), bottom.y()));
                }
                const auto top = fromLogical(muse::PointF(x1, centerY - 13));
                const auto bottom = fromLogical(muse::PointF(x1, centerY + 13));
                painter->drawLine(QPointF(top.x(), top.y()), QPointF(bottom.x(), bottom.y()));
                painter->setPen(QPen(QColor(34, 130, 186, 180), 1));
            }
        }
    }
    painter->restore();
}

void NotationPaintView::paintVoiceProblems(QPainter* painter)
{
    if (!notation() || !notation()->elements()->msScore() || !studioProjectSession()->project()) {
        return;
    }
    const auto* score = notation()->elements()->msScore();
    const QVariantMap arrangement = voiceStudioArrangement();
    const QVariantList included = arrangement.value("includedStaves").toList();
    QSet<int> staves;
    for (const QVariant& part : included) {
        const int staff = part.toMap().value("staff").toInt();
        if (staff >= 0 && staff < int(score->nstaves())) {
            staves.insert(staff);
        }
    }
    if (included.isEmpty()) {
        // Before the user saves an arrangement, outline only recognisable
        // written choir staves. Staff zero may be an unrelated instrument.
        for (const QVariant& part : voiceStudioSuggestedStaves()) {
            const QVariantMap mapping = part.toMap();
            const int staff = mapping.contains("staff") ? mapping.value("staff").toInt() : -1;
            if (staff >= 0 && staff < int(score->nstaves())) {
                staves.insert(staff);
            }
        }
    }
    if (staves.isEmpty()) {
        return;
    }
    const int transpose = arrangement.value("transposeSemitones").toInt();
    const QJsonArray clips = QJsonDocument::fromJson(studioProjectSession()->project()->voiceStudioSession())
                             .object().value("clips").toArray();
    const auto& passages = score->repeatList(true);
    const auto& timeline = score->tempoTimeline(true);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(QColor(205, 26, 45), 2));
    painter->setBrush(QColor(230, 38, 48, 90));
    for (const auto* page : notation()->elements()->pages()) {
        for (const auto* system : page->systems()) {
            const auto bounds = system->canvasBoundingRect();
            const auto visible = fromLogical(muse::RectF(bounds.left(), bounds.top(), bounds.width(), bounds.height()));
            if (!visible.toQRectF().intersects(QRectF(0, 0, width(), height()))) {
                continue;
            }
            for (const auto* measureBase : system->measures()) {
                if (!measureBase->isMeasure()) {
                    continue;
                }
                const auto* measure = engraving::toMeasure(measureBase);
                for (const auto* segment = measure->first(engraving::SegmentType::ChordRest);
                     segment; segment = segment->next(engraving::SegmentType::ChordRest)) {
                    for (int staff : staves) {
                        for (int voiceIndex = 0; voiceIndex < 4; ++voiceIndex) {
                            const auto* element = segment->element(staff * 4 + voiceIndex);
                            if (!element || !element->isChord()) {
                                continue;
                            }
                            const auto* chord = engraving::toChord(element);
                            const int tick = chord->tick().ticks();
                            for (size_t noteIndex = 0; noteIndex < chord->notes().size(); ++noteIndex) {
                                const auto* note = chord->notes()[noteIndex];
                                if (note->tieBack()) {
                                    continue; // The first note owns the complete tied render.
                                }
                                bool played = false;
                                bool problem = m_voiceSamples.empty() || clips.isEmpty();
                                const QJsonObject clip = voice::clipForWrittenNote(clips, tick, int(note->track()), int(noteIndex));
                                const int begin = int(qint64(clip.value("sourceStartMs").toInt()) * m_processingRate / 1000);
                                const int end = int(qint64(clip.value("sourceEndMs").toInt()) * m_processingRate / 1000);
                                const int offset = clip.value("scoreOffsetTicks").toInt();
                                const double stretch = clip.value("stretch").toDouble(1);
                                const int pitch = clip.value("outputPitch").toInt(note->pitch()) + transpose;
                                const double frequency = 440.0 * std::pow(2.0, (pitch - 69) / 12.0);
                                if (!problem) {
                                    problem = begin < 0 || end > int(m_voiceSamples.size())
                                              || end - begin < m_processingRate * 0.075 || offset < -9600 || offset > 9600
                                              || stretch < 0.4 || stretch > 2.5 || pitch < 0 || pitch > 127
                                              || frequency < 50 || frequency > 1400;
                                }
                                for (const engraving::RepeatSegment* passage : passages) {
                                    if (tick < passage->tick || tick >= passage->endTick()) {
                                        continue;
                                    }
                                    played = true;
                                    const int playbackTick = passage->utick + tick - passage->tick;
                                    int endTick = tick + chord->actualTicks().ticks();
                                    const engraving::Note* tied = note;
                                    int ties = 0;
                                    for (; ties < 64 && tied->tieFor() && tied->tieFor()->endNote(); ++ties) {
                                        tied = tied->tieFor()->endNote();
                                        endTick = tied->chord()->tick().ticks() + tied->chord()->actualTicks().ticks();
                                    }
                                    if (voice::clipStartsBeforePlayback(playbackTick, offset) || endTick > passage->endTick()
                                        || ties == 64) {
                                        problem = true;
                                        break;
                                    }
                                    const double start = timeline.utick2utime(playbackTick + offset);
                                    const double length = (timeline.utick2utime(playbackTick + endTick - tick)
                                                           - timeline.utick2utime(playbackTick)) * stretch;
                                    if (!std::isfinite(start) || !std::isfinite(length) || start < 0 || length <= 0
                                        || start + length > 240) {
                                        problem = true;
                                        break;
                                    }
                                }
                                if (played && !problem) {
                                    const auto key = std::make_pair(begin, end);
                                    auto it = m_voiceSliceValid.find(key);
                                    if (it == m_voiceSliceValid.end()) {
                                        bool valid = true;
                                        try {
                                            // Validate the short voiced core, not a full
                                            // multi-minute epoch scan on the paint thread.
                                            const int attack = std::min(int(m_processingRate * 0.035), int((end - begin) * 0.14));
                                            const int release = std::min(int(m_processingRate * 0.025), int((end - begin) * 0.10));
                                            const int coreBegin = begin + attack;
                                            const int coreEnd = end - release;
                                            const double hz = voice::estimatePitch(m_voiceSamples, m_processingRate, coreBegin, coreEnd);
                                            valid = hz >= 65 && hz <= 900 && coreEnd - coreBegin >= 5 * m_processingRate / hz;
                                        } catch (const std::exception&) {
                                            valid = false;
                                        }
                                        it = m_voiceSliceValid.emplace(key, valid).first;
                                    }
                                    problem = !it->second;
                                }
                                if (!played || !problem) {
                                    continue;
                                }
                                const auto box = note->canvasBoundingRect();
                                const QRectF viewBox
                                    = fromLogical(muse::RectF(box.left(), box.top(), box.width(), box.height())).toQRectF();
                                const QPointF center = viewBox.center();
                                painter->drawEllipse(center, std::max(5.0, viewBox.width() / 2 + 2),
                                                     std::max(5.0, viewBox.height() / 2 + 2));
                            }
                        }
                    }
                }
            }
        }
    }
    painter->restore();
}

static QByteArray makeVoiceWav(const std::vector<float>& samples, int rate)
{
    const quint32 dataSize = quint32(samples.size() * 2);
    QByteArray result(44 + dataSize, '\0');
    char* data = result.data();
    memcpy(data, "RIFF", 4);
    qToLittleEndian<quint32>(36 + dataSize, reinterpret_cast<uchar*>(data + 4));
    memcpy(data + 8, "WAVEfmt ", 8);
    qToLittleEndian<quint32>(16, reinterpret_cast<uchar*>(data + 16));
    qToLittleEndian<quint16>(1, reinterpret_cast<uchar*>(data + 20));
    qToLittleEndian<quint16>(1, reinterpret_cast<uchar*>(data + 22));
    qToLittleEndian<quint32>(quint32(rate), reinterpret_cast<uchar*>(data + 24));
    qToLittleEndian<quint32>(quint32(rate * 2), reinterpret_cast<uchar*>(data + 28));
    qToLittleEndian<quint16>(2, reinterpret_cast<uchar*>(data + 32));
    qToLittleEndian<quint16>(16, reinterpret_cast<uchar*>(data + 34));
    memcpy(data + 36, "data", 4);
    qToLittleEndian<quint32>(dataSize, reinterpret_cast<uchar*>(data + 40));
    float peak = 0;
    for (float sample : samples) {
        peak = std::max(peak, std::abs(sample));
    }
    const float gain = peak > 0.97f ? 0.97f / peak : 1.0f;
    for (size_t i = 0; i < samples.size(); ++i) {
        const qint16 value = qint16(std::round(std::clamp(samples[i] * gain, -1.0f, 1.0f) * 32767));
        qToLittleEndian<qint16>(value, reinterpret_cast<uchar*>(data + 44 + i * 2));
    }
    return result;
}

static QString writeVoiceExport(const QUrl& destination, const std::vector<float>& samples, int rate,
                                const muse::io::path_t& scorePath, bool mp3Requested = false, int maxSeconds = 240)
{
    if (!destination.isLocalFile() || samples.empty() || rate < 8000 || samples.size() > size_t(rate) * size_t(maxSeconds)) {
        return QStringLiteral("Choose a local audio output and a nonempty render within the length limit.");
    }
    const QFileInfo target(destination.toLocalFile());
    const bool mp3 = target.suffix().compare("mp3", Qt::CaseInsensitive) == 0;
    if ((mp3Requested && !mp3) || (!mp3Requested && target.suffix().compare("wav", Qt::CaseInsensitive) != 0)
        || target.isSymbolicLink() || target.absoluteFilePath() == QFileInfo(scorePath.toQString()).absoluteFilePath()) {
        return QStringLiteral("Choose a .wav or supported .mp3 output path separate from the score copy.");
    }
    QByteArray audio;
    if (mp3) {
#ifdef MUE_VOICE_STUDIO_MP3
        audio = voice::encodeProcessedMp3(samples, rate);
        if (audio.isEmpty()) {
            return QStringLiteral("MP3 encoding failed; export WAV instead.");
        }
#else
        return QStringLiteral("This build has no MP3 encoder; export WAV instead.");
#endif
    } else {
        audio = makeVoiceWav(samples, rate);
    }
    QSaveFile file(target.absoluteFilePath());
    if (!file.open(QIODevice::WriteOnly)) {
        return QStringLiteral("Cannot write this audio output path.");
    }
    if (file.write(audio) != audio.size() || !file.commit()) {
        return QStringLiteral("Audio export failed; check free disk space and permissions.");
    }
    return {};
}

std::vector<float> NotationPaintView::selectedVoiceSamples(bool processed, int transpose, QString& error) const
{
    const QVariantMap selected = selectedVoiceClip();
    if (!selected.value("tagged").toBool() || m_voiceSamples.empty() || transpose < -24 || transpose > 24) {
        error = QStringLiteral("Select a tagged written note and choose a transposition within 24 semitones.");
        return {};
    }
    const int begin = int(qint64(selected.value("sourceStartMs").toInt()) * m_processingRate / 1000);
    const int end = int(qint64(selected.value("sourceEndMs").toInt()) * m_processingRate / 1000);
    if (begin < 0 || end > int(m_voiceSamples.size()) || end - begin < m_processingRate * 0.075) {
        error = QStringLiteral("The selected source slice is invalid or shorter than 75 ms.");
        return {};
    }
    std::vector<float> output;
    if (!processed) {
        output.assign(m_voiceSamples.begin() + begin, m_voiceSamples.begin() + end);
    } else {
        const int target = selected.value("outputPitch").toInt() + transpose;
        const auto* score = notation()->elements()->msScore();
        const int tick = selected.value("tick").toInt();
        const auto& timeline = score->tempoTimeline(false);
        const auto notes = notation()->interaction()->selection()->notes();
        if (notes.size() != 1 || target < 0 || target > 127) {
            error = QStringLiteral("Select one pitched note in the supported MIDI range.");
            return {};
        }
        const int noteEnd = tick + notes.front()->chord()->actualTicks().ticks();
        const double length = (timeline.utick2utime(noteEnd) - timeline.utick2utime(tick))
                              * selected.value("stretchPercent").toDouble() / 100.0;
        if (!std::isfinite(length) || length <= 0 || length > 240) {
            error = QStringLiteral("The selected note exceeds the four-minute preview limit.");
            return {};
        }
        const int frames = int(std::round(length * m_processingRate));
        try {
            output = voice::synthesize(m_voiceSamples, m_processingRate, begin, end,
                                       440.0 * std::pow(2.0, (target - 69) / 12.0), frames);
        } catch (const std::exception& e) {
            error = QString::fromUtf8(e.what());
            return {};
        }
    }
    return output;
}

QString NotationPaintView::exportSelectedVoicePreview(const QUrl& destination, bool processed, int transpose)
{
    QString error;
    const std::vector<float> samples = selectedVoiceSamples(processed, transpose, error);
    if (!error.isEmpty()) {
        return error;
    }
    return writeVoiceExport(destination, samples, m_processingRate, studioProjectSession()->project()->path());
}

QString NotationPaintView::renderVoiceStudioAudio(const QVariantList& staves, int transpose, bool followDynamics,
                                                  bool generated, int limitSeconds, std::vector<float>& output, int& outputRate)
{
    if ((!generated && (!m_voiceStudioCopy || m_voiceSamples.empty())) || !notation() || !studioProjectSession()->project()
        || staves.isEmpty() || staves.size() > 4 || transpose < -24 || transpose > 24) {
        return QStringLiteral("Choose one to four written singer staves with Map choir staves; recorded mode needs a tagged voice.");
    }
    auto* score = notation()->elements()->msScore();
    if (!score) {
        return QStringLiteral("No editable score is open.");
    }
    const auto& passages = score->repeatList(true);
    if (passages.empty()) {
        return QStringLiteral("The score has no playable written measures.");
    }
    QSet<int> selectedStaves;
    QSet<QString> selectedRoles;
    QHash<int, QString> roles;
    for (const QVariant& value : staves) {
        const QVariantMap mapping = value.toMap();
        const int staff = mapping.value("staff").toInt();
        const QString role = mapping.value("name").toString();
        if (staff < 0 || staff >= int(score->nstaves()) || selectedStaves.contains(staff)) {
            return QStringLiteral("Each included voice needs a distinct, existing written staff.");
        }
        if ((role != "S" && role != "A" && role != "T" && role != "B") || selectedRoles.contains(role)) {
            return QStringLiteral("Map each included written staff to a distinct choir voice label.");
        }
        selectedStaves.insert(staff);
        selectedRoles.insert(role);
        roles.insert(staff, role);
    }
    const auto project = studioProjectSession()->project();
    QJsonObject root = QJsonDocument::fromJson(project->voiceStudioSession()).object();
    const QJsonArray clips = root.value("clips").toArray();
    if (!generated && clips.isEmpty()) {
        return QStringLiteral("Tag a voiced source slice on at least one written note first.");
    }
    const auto& timeline = score->tempoTimeline(true);
    const voice::StaffDynamics dynamics = followDynamics ? voice::collectPlaybackDynamics(score, passages) : voice::StaffDynamics();
    const int rate = generated ? 24000 : m_processingRate;
    const int maxDuration = generated ? 1200 : 240;
    const int maxFrames = (limitSeconds > 0 ? limitSeconds : maxDuration) * rate;
    std::vector<float> mix;
    std::map<std::pair<int, int>, voice::SourcePlan> preparedSlices;
    std::map<std::pair<int, int>, std::vector<float> > vowelTables;
    int rendered = 0;
    for (const engraving::RepeatSegment* passage : passages) {
        for (const engraving::Measure* measure : passage->measureList()) {
            for (const engraving::Segment* segment = measure->first(engraving::SegmentType::ChordRest);
                 segment; segment = segment->next(engraving::SegmentType::ChordRest)) {
                for (int staff : selectedStaves) {
                    for (int voiceIndex = 0; voiceIndex < 4; ++voiceIndex) {
                        const int track = staff * 4 + voiceIndex;
                        const auto* element = segment->element(track);
                        if (!element || !element->isChord()) {
                            continue;
                        }
                        const auto* chord = engraving::toChord(element);
                        const int tick = chord->tick().ticks();
                        for (size_t noteIndex = 0; noteIndex < chord->notes().size(); ++noteIndex) {
                            const auto* note = chord->notes()[noteIndex];
                            const QJsonObject clip = generated ? QJsonObject() : voice::clipForWrittenNote(clips, tick, track,
                                                                                                           int(noteIndex));
                            const int offset = generated ? 0 : clip.value("scoreOffsetTicks").toInt();
                            const int playbackTick = passage->utick + tick - passage->tick;
                            const double startSeconds = timeline.utick2utime(playbackTick + offset);
                            if (limitSeconds > 0 && std::isfinite(startSeconds) && startSeconds >= limitSeconds) {
                                continue; // Notes beyond the audition cannot invalidate its opening passage.
                            }
                            if (note->tieBack()) {
                                const auto* first = note->tieBack()->startNote();
                                if (first && first->chord()->tick().ticks() < passage->tick) {
                                    return QStringLiteral("A tie starts outside this repeat passage; its playback mapping is ambiguous.");
                                }
                                continue;
                            }
                            const int begin = int(qint64(clip.value("sourceStartMs").toInt()) * rate / 1000);
                            const int end = int(qint64(clip.value("sourceEndMs").toInt()) * rate / 1000);
                            const double stretch = generated ? 1.0 : clip.value("stretch").toDouble(1);
                            // Playback pitch includes written ottava/capo offsets; no clip override or new transposition.
                            const int target = generated ? note->ppitch() : clip.value("outputPitch").toInt(note->pitch()) + transpose;
                            const double hz = 440.0 * std::pow(2.0, (target - 69) / 12.0);
                            if ((!generated && (begin < 0 || end > int(m_voiceSamples.size()) || end - begin < rate * 0.075
                                                || offset < -9600 || offset > 9600 || stretch < 0.4 || stretch > 2.5))
                                || target < 0 || target > 127 || (generated && (hz < 30 || hz > 1400))) {
                                return QStringLiteral("A note has an invalid source slice, offset, duration, or unsupported sounding pitch.");
                            }
                            if (voice::clipStartsBeforePlayback(playbackTick, offset)) {
                                return QStringLiteral("A clip begins before the score starts; reduce its negative offset.");
                            }
                            int endTick = tick + chord->actualTicks().ticks();
                            const engraving::Note* tied = note;
                            for (int ties = 0; ties < 64 && tied->tieFor() && tied->tieFor()->endNote(); ++ties) {
                                tied = tied->tieFor()->endNote();
                                endTick = tied->chord()->tick().ticks() + tied->chord()->actualTicks().ticks();
                            }
                            if (endTick > passage->endTick()) {
                                return QStringLiteral("A tied note crosses a repeat jump; edit the tie or export a shorter section.");
                            }
                            const double noteSeconds = timeline.utick2utime(playbackTick + endTick - tick)
                                                       - timeline.utick2utime(playbackTick);
                            if (!std::isfinite(startSeconds) || !std::isfinite(noteSeconds) || startSeconds < 0
                                || noteSeconds <= 0) {
                                return QStringLiteral("A written note has invalid playback timing; check its tempo and clip offset.");
                            }
                            if (startSeconds > maxDuration || noteSeconds * stretch > maxDuration) {
                                return QStringLiteral("A written note or clip exceeds this renderer's duration limit.");
                            }
                            const int start = int(std::round(startSeconds * rate));
                            const int frames = int(std::round(noteSeconds * stretch * rate));
                            if (limitSeconds > 0 && start >= maxFrames) {
                                continue; // Audition only the opening seconds, including repeated passages.
                            }
                            if (start < 0 || frames <= 0 || (limitSeconds == 0 && (start > maxFrames || frames > maxFrames - start))) {
                                return QStringLiteral("A note exceeds this renderer's duration limit; export a shorter score.");
                            }
                            const int outputFrames = limitSeconds > 0 ? std::min(frames, maxFrames - start) : frames;
                            if (++rendered > 8000) {
                                return QStringLiteral("Too many notes for a single render; export a smaller score.");
                            }
                            const QString role = roles.value(staff);
                            std::vector<float> voiced;
                            if (generated) {
                                const int roleIndex = role == "S" ? 0 : role == "A" ? 1 : role == "T" ? 2 : 3;
                                const auto key = std::make_pair(roleIndex, target);
                                auto it = vowelTables.find(key);
                                if (it == vowelTables.end()) {
                                    it = vowelTables.emplace(key, voice::vowelTable(voice::VowelRole(roleIndex), hz, rate)).first;
                                }
                                voiced = voice::synthesizeVowel(it->second, hz, rate, outputFrames);
                            } else {
                                try {
                                    const auto key = std::make_pair(begin, end);
                                    auto it = preparedSlices.find(key);
                                    if (it == preparedSlices.end()) {
                                        it = preparedSlices.emplace(key, voice::prepare(m_voiceSamples, rate, begin, end)).first;
                                    }
                                    voiced = voice::synthesize(m_voiceSamples, rate, it->second, hz, frames);
                                } catch (const std::exception& e) {
                                    return QStringLiteral("Written note %1: %2").arg(rendered).arg(QString::fromUtf8(e.what()));
                                }
                            }
                            if (mix.size() < size_t(start + outputFrames)) {
                                mix.resize(start + outputFrames, 0);
                            }
                            const float warmth = role == "B" ? 0.8f : role == "A" ? 0.6f : role == "T" ? 0.5f : 0.3f;
                            const float brightness = role == "S" ? 0.75f : role == "T" ? 0.5f : 0.3f;
                            float low = 0;
                            const float gain = 0.7f * voice::writtenGainAt(dynamics, staff, playbackTick)
                                               / std::sqrt(float(staves.size()));
                            for (int i = 0; i < outputFrames; ++i) {
                                float shaped = voiced[i];
                                if (!generated) {
                                    // Legacy recorded-source spectral balance; no pitch changes.
                                    low += 0.15f * (voiced[i] - low);
                                    shaped = voiced[i] * (0.75f + warmth * 0.1f)
                                             + low * warmth * 0.2f + (voiced[i] - low) * brightness * 0.2f;
                                }
                                mix[start + i] += shaped * gain;
                            }
                        }
                    }
                }
            }
        }
    }
    if (!rendered) {
        return QStringLiteral("The chosen staff subset contains no pitched written notes.");
    }
    mix.resize(std::min(size_t(maxFrames), mix.size() + size_t(rate / 20)), 0);
    output = std::move(mix);
    outputRate = rate;
    return {};
}

QString NotationPaintView::exportVoiceStudioAudio(const QUrl& destination, const QVariantList& staves, int transpose,
                                                  bool followDynamics, bool mp3, bool generated)
{
    std::vector<float> mix;
    int rate = 0;
    const QString renderError = renderVoiceStudioAudio(staves, transpose, followDynamics, generated, 0, mix, rate);
    if (!renderError.isEmpty()) {
        return renderError;
    }
    const auto project = studioProjectSession()->project();
    const QString error = writeVoiceExport(destination, mix, rate, project->path(), mp3, generated ? 1200 : 240);
    if (!error.isEmpty() || generated) {
        return error; // A notation-only render must never modify the original score or the copy.
    }
    QJsonObject root = QJsonDocument::fromJson(project->voiceStudioSession()).object();
    root.insert("includedStaves", QJsonArray::fromVariantList(staves));
    root.insert("transposeSemitones", transpose);
    root.insert("followDynamics", followDynamics);
    if (!project->setVoiceStudioData(QJsonDocument(root).toJson(QJsonDocument::Compact), project->voiceStudioSource())) {
        return QStringLiteral("Audio exported, but arrangement settings could not be saved in the score copy.");
    }
    emit voiceStudioChanged();
    scheduleRedraw();
    return {};
}

QString NotationPaintView::auditionGeneratedChoir(const QVariantList& staves, bool wholeChoir)
{
#ifdef Q_OS_WIN
    if (voiceRecording()) {
        return QStringLiteral("Stop recording before auditioning the generated choir.");
    }
    std::vector<float> mix;
    int rate = 0;
    // Rendering is the same choir-only path as WAV export. A whole-score
    // audition can take time to prepare; playback itself is queued in chunks.
    const QString error = renderVoiceStudioAudio(staves, 0, true, true, wholeChoir ? 0 : 12, mix, rate);
    if (!error.isEmpty()) {
        return error;
    }
    closeVoicePlayback();
    WAVEFORMATEX format {};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = DWORD(rate);
    format.wBitsPerSample = 16;
    format.nBlockAlign = 2;
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    if (waveOutOpen(&m_voiceIO->output, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        return QStringLiteral("No usable Windows audio output device; export a WAV instead.");
    }
    m_voiceIO->playing = makeVoiceWav(mix, rate);
    m_voiceIO->playbackRate = rate;
    m_voiceIO->playbackOffset = 44;
    if (!queueVoicePlaybackChunk() || (m_voiceIO->playbackOffset < m_voiceIO->playing.size() && !queueVoicePlaybackChunk())) {
        closeVoicePlayback();
        return QStringLiteral("Could not play the generated choir; export a WAV instead.");
    }
    m_voiceIO->timer.start();
    return {};
#else
    Q_UNUSED(staves)
    Q_UNUSED(wholeChoir)
    return QStringLiteral("Native choir audition currently requires Windows; export the WAV instead.");
#endif
}

void NotationPaintView::stopGeneratedChoir()
{
    closeVoicePlayback();
}

bool NotationPaintView::voiceRecording() const
{
#ifdef Q_OS_WIN
    return m_voiceIO && m_voiceIO->input;
#else
    return false;
#endif
}

void NotationPaintView::discardVoiceRecording()
{
#ifdef Q_OS_WIN
    if (!voiceRecording()) {
        return;
    }
    waveInStop(m_voiceIO->input);
    waveInReset(m_voiceIO->input);
    waveInUnprepareHeader(m_voiceIO->input, &m_voiceIO->captureHeader, sizeof(WAVEHDR));
    waveInClose(m_voiceIO->input);
    m_voiceIO->input = nullptr;
    m_voiceIO->capture.clear();
    if (!m_voiceIO->output) {
        m_voiceIO->timer.stop();
    }
    emit voiceRecordingChanged();
#endif
}

bool NotationPaintView::queueVoicePlaybackChunk()
{
#ifdef Q_OS_WIN
    if (!m_voiceIO->output || m_voiceIO->playbackRate <= 0 || m_voiceIO->playbackOffset >= m_voiceIO->playing.size()) {
        return false;
    }
    WAVEHDR* header = nullptr;
    for (WAVEHDR& slot : m_voiceIO->choirHeaders) {
        if (!(slot.dwFlags & WHDR_PREPARED)) {
            header = &slot;
            break;
        }
    }
    if (!header) {
        return false; // Both chunks are already queued; try again when one finishes.
    }
    *header = {};
    header->lpData = m_voiceIO->playing.data() + m_voiceIO->playbackOffset;
    header->dwBufferLength = DWORD(std::min(qsizetype(m_voiceIO->playbackRate * 2 * 12),
                                            m_voiceIO->playing.size() - m_voiceIO->playbackOffset));
    if (waveOutPrepareHeader(m_voiceIO->output, header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
        *header = {};
        return false;
    }
    if (waveOutWrite(m_voiceIO->output, header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
        waveOutUnprepareHeader(m_voiceIO->output, header, sizeof(WAVEHDR));
        *header = {};
        return false;
    }
    m_voiceIO->playbackOffset += header->dwBufferLength;
    return true;
#else
    return false;
#endif
}

void NotationPaintView::closeVoicePlayback()
{
#ifdef Q_OS_WIN
    if (!m_voiceIO || !m_voiceIO->output) {
        return;
    }
    waveOutReset(m_voiceIO->output);
    if (m_voiceIO->playbackHeader.dwFlags & WHDR_PREPARED) {
        waveOutUnprepareHeader(m_voiceIO->output, &m_voiceIO->playbackHeader, sizeof(WAVEHDR));
    }
    for (WAVEHDR& header : m_voiceIO->choirHeaders) {
        if (header.dwFlags & WHDR_PREPARED) {
            waveOutUnprepareHeader(m_voiceIO->output, &header, sizeof(WAVEHDR));
        }
        header = {};
    }
    waveOutClose(m_voiceIO->output);
    m_voiceIO->output = nullptr;
    m_voiceIO->playbackHeader = {};
    m_voiceIO->playbackRate = 0;
    m_voiceIO->playbackOffset = 44;
    m_voiceIO->playing.clear();
    if (!voiceRecording()) {
        m_voiceIO->timer.stop();
    }
#endif
}

QString NotationPaintView::startVoiceRecording()
{
#ifdef Q_OS_WIN
    if (!m_voiceStudioCopy || !studioProjectSession()->project() || voiceRecording()) {
        return QStringLiteral("Open a Voice Studio copy and stop any current recording first.");
    }
    if (!QJsonDocument::fromJson(studioProjectSession()->project()->voiceStudioSession()).object().value("clips").toArray().isEmpty()) {
        return QStringLiteral("Existing note tags refer to the current source; recording over them is blocked.");
    }
    closeVoicePlayback();
    WAVEFORMATEX format {};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = 48000;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 2;
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    if (waveInOpen(&m_voiceIO->input, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        m_voiceIO->input = nullptr;
        return QStringLiteral("No usable Windows microphone device; connect one and allow desktop microphone access.");
    }
    m_voiceIO->capture.resize(int(format.nAvgBytesPerSec * 240));
    m_voiceIO->captureHeader = {};
    m_voiceIO->captureHeader.lpData = m_voiceIO->capture.data();
    m_voiceIO->captureHeader.dwBufferLength = DWORD(m_voiceIO->capture.size());
    const bool prepared = waveInPrepareHeader(m_voiceIO->input, &m_voiceIO->captureHeader, sizeof(WAVEHDR)) == MMSYSERR_NOERROR;
    const bool queued = prepared && waveInAddBuffer(m_voiceIO->input, &m_voiceIO->captureHeader, sizeof(WAVEHDR)) == MMSYSERR_NOERROR;
    const bool started = queued && waveInStart(m_voiceIO->input) == MMSYSERR_NOERROR;
    if (!started) {
        discardVoiceRecording();
        return QStringLiteral("Microphone capture could not start; check the recording device and Windows permissions.");
    }
    m_voiceIO->startedMs = QDateTime::currentMSecsSinceEpoch();
    m_voiceIO->timer.start();
    emit voiceRecordingChanged();
    return {};
#else
    return QStringLiteral("Native microphone capture currently requires Windows; import a local PCM WAV instead.");
#endif
}

QString NotationPaintView::stopVoiceRecording()
{
#ifdef Q_OS_WIN
    if (!voiceRecording() || !studioProjectSession()->project()) {
        return QStringLiteral("There is no active microphone recording.");
    }
    waveInStop(m_voiceIO->input);
    waveInReset(m_voiceIO->input);
    const int bytes = int(m_voiceIO->captureHeader.dwBytesRecorded & ~DWORD(1));
    if (bytes < 48000 * 2 / 10 || bytes > m_voiceIO->capture.size()) {
        discardVoiceRecording();
        return QStringLiteral("Record at least a tenth of a second before stopping.");
    }
    std::vector<float> source(bytes / 2);
    const uchar* data = reinterpret_cast<const uchar*>(m_voiceIO->capture.constData());
    for (int i = 0; i < int(source.size()); ++i) {
        source[i] = qFromLittleEndian<qint16>(data + i * 2) / 32768.0f;
    }
    discardVoiceRecording();
    const auto project = studioProjectSession()->project();
    if (!project->setVoiceStudioData(project->voiceStudioSession(), makeVoiceWav(source, 48000))) {
        return QStringLiteral("The microphone recording could not be embedded in this score copy.");
    }
    refreshVoiceStudio();
    return {};
#else
    return QStringLiteral("Native microphone capture currently requires Windows.");
#endif
}

QString NotationPaintView::auditionVoiceSlice(bool processed, int transpose)
{
#ifdef Q_OS_WIN
    if (voiceRecording()) {
        return QStringLiteral("Stop recording before auditioning a source slice.");
    }
    QString error;
    const std::vector<float> samples = selectedVoiceSamples(processed, transpose, error);
    if (!error.isEmpty()) {
        return error;
    }
    closeVoicePlayback();
    WAVEFORMATEX format {};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = DWORD(m_processingRate);
    format.wBitsPerSample = 16;
    format.nBlockAlign = 2;
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    if (waveOutOpen(&m_voiceIO->output, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        m_voiceIO->output = nullptr;
        return QStringLiteral("No usable Windows audio output device; export a preview WAV instead.");
    }
    m_voiceIO->playing = makeVoiceWav(samples, m_processingRate);
    m_voiceIO->playbackHeader = {};
    m_voiceIO->playbackHeader.lpData = m_voiceIO->playing.data() + 44;
    m_voiceIO->playbackHeader.dwBufferLength = DWORD(m_voiceIO->playing.size() - 44);
    const bool prepared = waveOutPrepareHeader(m_voiceIO->output, &m_voiceIO->playbackHeader, sizeof(WAVEHDR)) == MMSYSERR_NOERROR;
    if (!prepared || waveOutWrite(m_voiceIO->output, &m_voiceIO->playbackHeader, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
        closeVoicePlayback();
        return QStringLiteral("Could not play the note preview; export a preview WAV instead.");
    }
    m_voiceIO->timer.start();
    return {};
#else
    Q_UNUSED(processed)
    Q_UNUSED(transpose)
    return QStringLiteral("Native audition currently requires Windows; export the note preview WAV instead.");
#endif
}

QVariantMap NotationPaintView::voiceStudioArrangement() const
{
    return studioProjectSession()->project()
           ? QJsonDocument::fromJson(studioProjectSession()->project()->voiceStudioSession()).object().toVariantMap()
           : QVariantMap();
}

QString NotationPaintView::voiceStudioNoteProgression(const QVariantList& staves, int transpose) const
{
    if (!notation() || !notation()->elements()->msScore() || staves.isEmpty() || transpose < -24 || transpose > 24) {
        return QStringLiteral("Include at least one written part and choose a valid arrangement shift.");
    }
    const auto* score = notation()->elements()->msScore();
    const auto& timeline = score->tempoTimeline(false);
    const QJsonArray clips = QJsonDocument::fromJson(studioProjectSession()->project()->voiceStudioSession())
                             .object().value("clips").toArray();
    QStringList lines;
    static const char* names[] = { "C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B" };
    for (const QVariant& value : staves) {
        const QVariantMap role = value.toMap();
        const int staff = role.value("staff").toInt();
        if (staff < 0 || staff >= int(score->nstaves())) {
            return QStringLiteral("A chosen voice has no written staff.");
        }
        QStringList notes;
        for (const engraving::Measure* measure = score->firstMeasure(); measure && notes.size() < 512; measure = measure->nextMeasure()) {
            for (const engraving::Segment* segment = measure->first(engraving::SegmentType::ChordRest);
                 segment && notes.size() < 512; segment = segment->next(engraving::SegmentType::ChordRest)) {
                for (int v = 0; v < 4 && notes.size() < 512; ++v) {
                    const auto* element = segment->element(staff * 4 + v);
                    if (!element || !element->isChord()) {
                        continue;
                    }
                    const auto* chord = engraving::toChord(element);
                    for (size_t n = 0; n < chord->notes().size(); ++n) {
                        const auto* note = chord->notes()[n];
                        if (note->tieBack()) {
                            continue;
                        }
                        int pitch = note->pitch();
                        for (const auto& clipValue : clips) {
                            const QJsonObject clip = clipValue.toObject();
                            if (clip.value("track").toInt(-1) == int(note->track())
                                && clip.value("tick").toInt(-1) == chord->tick().ticks()
                                && clip.value("noteIndex").toInt(-1) == int(n)) {
                                pitch = clip.value("outputPitch").toInt(pitch);
                                break;
                            }
                        }
                        pitch += transpose;
                        const QString target = pitch >= 0 && pitch < 128
                                               ? QString::fromUtf8(names[pitch % 12]) + QString::number(pitch / 12 - 1)
                                               : QStringLiteral("out of range");
                        notes.append(QStringLiteral("%1s %2→%3").arg(timeline.utick2utime(chord->tick().ticks()), 0, 'f', 2)
                                     .arg(QString::fromUtf8(names[note->pitch() % 12]) + QString::number(note->pitch() / 12 - 1))
                                     .arg(target));
                        if (notes.size() >= 512) {
                            notes.append(QStringLiteral("… more written notes omitted from preview"));
                            break;
                        }
                    }
                }
            }
        }
        lines.append(QStringLiteral("%1 · staff %2: %3").arg(role.value("name").toString())
                     .arg(staff + 1).arg(notes.join(QStringLiteral("  |  "))));
    }
    return lines.join(QStringLiteral("\n\n"));
}

QString NotationPaintView::voiceStudioTempoChanges() const
{
    return voice::tempoChangeReport(notation() && notation()->elements()
                                    ? notation()->elements()->msScore() : nullptr);
}

QString NotationPaintView::saveVoiceStudioArrangement(const QVariantList& staves, int transpose, bool followDynamics)
{
    if (!m_voiceStudioCopy || !studioProjectSession()->project() || staves.isEmpty() || staves.size() > 4
        || transpose < -24 || transpose > 24 || !notation() || !notation()->elements()->msScore()) {
        return QStringLiteral("Include one to four written parts and choose a key shift within 24 semitones.");
    }
    QSet<int> seenStaves;
    QSet<QString> seenRoles;
    for (const QVariant& value : staves) {
        const QVariantMap part = value.toMap();
        const int staff = part.contains("staff") ? part.value("staff").toInt() : -1;
        const QString role = part.value("name").toString();
        if (staff < 0 || staff >= int(notation()->elements()->msScore()->nstaves()) || seenStaves.contains(staff)
            || (role != "S" && role != "A" && role != "T" && role != "B") || seenRoles.contains(role)) {
            return QStringLiteral("Each included choir voice must map to a different existing written staff.");
        }
        seenStaves.insert(staff);
        seenRoles.insert(role);
    }
    const auto project = studioProjectSession()->project();
    QJsonObject root = QJsonDocument::fromJson(project->voiceStudioSession()).object();
    root.insert("includedStaves", QJsonArray::fromVariantList(staves));
    root.insert("transposeSemitones", transpose);
    root.insert("followDynamics", followDynamics);
    if (!project->setVoiceStudioData(QJsonDocument(root).toJson(QJsonDocument::Compact), project->voiceStudioSource())) {
        return QStringLiteral("Could not store the arrangement in the copied score.");
    }
    emit voiceStudioChanged();
    scheduleRedraw();
    return {};
}

QString NotationPaintView::removeSelectedVoiceTag()
{
    const QVariantMap selected = selectedVoiceClip();
    if (!selected.value("tagged").toBool() || !studioProjectSession()->project()) {
        return QStringLiteral("Select a tagged note before removing its source slice.");
    }
    const auto project = studioProjectSession()->project();
    QJsonObject root = QJsonDocument::fromJson(project->voiceStudioSession()).object();
    QJsonArray clips = root.value("clips").toArray();
    for (int i = clips.size() - 1; i >= 0; --i) {
        const QJsonObject clip = clips.at(i).toObject();
        if (clip.value("tick").toInt(-1) == selected.value("tick").toInt()
            && clip.value("track").toInt(-1) == selected.value("track").toInt()
            && clip.value("noteIndex").toInt(-1) == selected.value("noteIndex").toInt()) {
            clips.removeAt(i);
        }
    }
    root.insert("clips", clips);
    if (!project->setVoiceStudioData(QJsonDocument(root).toJson(QJsonDocument::Compact), project->voiceStudioSource())) {
        return QStringLiteral("Could not remove the tag from the score copy.");
    }
    emit voiceStudioSelectionChanged();
    scheduleRedraw();
    return {};
}
