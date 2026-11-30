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
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import MuseScore.Project
import MuseScore.AppShell

// Navigation only. Neither note interpretation nor realistic vocal synthesis
// should be claimed complete just because this guide can open a score.
Item {
    ScoresPageModel { id: scoresPageModel }
    VoiceStudioGuideModel { id: voiceStudioGuideModel }

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth

        ColumnLayout {
            width: Math.max(300, scroll.availableWidth - 48)
            x: 24
            spacing: 14

            Label {
                Layout.fillWidth: true
                Layout.topMargin: 24
                text: qsTrc("appshell", "Historical score and Voice Studio")
                font.pixelSize: 26
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Two connected tasks: write the old notes and performance markings in MuseScore, then, if wanted, make a separate editable Voice Studio copy to align your own recorded singing to those written notes. A recording is not required just to type music.")
                wrapMode: Text.WordWrap
            }
            RowLayout {
                spacing: 12
                Button {
                    text: qsTrc("appshell", "Open a score or copy…")
                    onClicked: scoresPageModel.openOther()
                }
                Button {
                    text: qsTrc("appshell", "Write a new score…")
                    onClicked: scoresPageModel.createNewScore()
                }
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 16
                text: qsTrc("appshell", "1. Write the music using the Score page")
                font.pixelSize: 20
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Type notes and rests with note input and the duration buttons. Use Palettes for key and time signatures, repeats, tempo, dynamics and other markings. Open an existing MusicXML as an editable starting point or enter the old music manually; compare uncertain transcriptions with the source. This workflow does not require OCR or writing XML code.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Search the Tempo palette for con moto, di moto, meno mosso and poco rit.; search Dynamics for p, f and norm. to return to ordinary loudness. Place an immediate tempo marking only where the pace changes: it applies to the score until the next change, not once per line. Select a relative marking in Score to choose its percentage of the previous tempo; the strip shows the resulting BPM, and Tempo and BPM… lists the score’s tempo points. Degree words such as di molto qualify an instruction: use a combined gradual marking or set its Properties, not a standalone speed change. Preserve unusual original text. A tempo word alone never establishes a universal BPM.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 16
                text: qsTrc("appshell", "2. Make a separate editable copy for your recording")
                font.pixelSize: 20
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Save the original as a local .mscz first, then use the button below or File → Create Voice Studio copy (recorded voice)… and choose a new unused filename. The copy should open with Voice Studio copy: directly below its tab. If an existing copy already shows that row, open it with Open a score or copy… above and import audio there—do not create another copy. Ordinary Save a copy does not initialize the Voice Studio controls.")
                wrapMode: Text.WordWrap
            }
            Button {
                text: qsTrc("appshell", "Create editable Voice Studio copy…")
                onClicked: voiceStudioGuideModel.createEditableCopy()
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "In that row, Import voice WAV… takes a local PCM16 recording, or Record voice uses the microphone on Windows. Select a written note, enter a source slice and tag it; audition the raw and processed versions. The written score supplies pitch, timing and independent SATB notes. A copied score does not need audio for its controls to appear. Recorded-source export needs a tagged slice; the separate synthetic wordless choir preview does not.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 16
                text: qsTrc("appshell", "3. Choose the correct written choir parts")
                font.pixelSize: 20
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Confirm each choir staff number before exporting; the first four staves of an orchestral score may be instruments. On the normal Score page, Hear wordless choir previews the first twelve seconds on Windows, and Export wordless SATB WAV renders independent written parts without a recording. Use Map choir staves if names are not recognised. This is an experimental synthetic vowel preview, not sampled singers, a natural child voice, or a fix to the built-in Choir Aahs preset. The recorded-source renderer still reuses one recording with simple tone filters.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                Layout.bottomMargin: 28
                text: qsTrc("appshell", "The present goal is a wordless choir tune; Hebrew word singing and notation OCR are separate future work. Realistic youth and Bass options need suitable licensed or consented voice sources and listening tests. This guide helps find controls; it does not claim that those sound-quality goals or every historical marking is already supported in playback.")
                wrapMode: Text.WordWrap
            }
        }
    }
}
