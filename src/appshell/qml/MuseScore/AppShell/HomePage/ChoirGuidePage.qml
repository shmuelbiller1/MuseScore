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
            spacing: 12

            Label {
                Layout.fillWidth: true
                Layout.topMargin: 24
                text: qsTrc("appshell", "Beginner guide: notes, lyrics and choir audio")
                font.pixelSize: 26
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "There are three separate things: the written score (notes and optional words), ordinary full-score playback (the standard instrument sounds), and the optional choir-only voice preview. You can hear or save the choir alone without recording yourself, changing the notes, or exporting the instruments with it.")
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
                text: qsTrc("appshell", "1. Enter or open the written music")
                font.pixelSize: 20
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Open an existing .mscz or MusicXML from your own computer, or create a new score. The Score page contains editable staves. Enter pitches and rests with note input and duration buttons; choose the correct staff and note length. Save a local .mscz copy before editing a valuable original. No microphone, internet connection, scan or XML coding is needed.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Add tempo, dynamics, repeats and other performance marks from Palettes. A tempo change applies until the next change, not just to one line. Select a note or tempo marking to read the effective BPM, or open Tempo and BPM… for the list. A word such as con moto has no universal BPM. Use p, f or norm. for written loudness instructions; norm. returns to ordinary loudness.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 16
                text: qsTrc("appshell", "2. Optional: put words under the notes")
                font.pixelSize: 20
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Select the first note of the intended singer staff, then press Ctrl+L to start a lyric. Type one syllable, not the entire line at once. Space goes to the next note for a new word; a hyphen goes to the next note for another syllable of the same word. Use underscore to extend a syllable over another note (a melisma). Escape ends lyric entry. Repeat on each separate S, A, T or B staff as needed; lyrics under one staff do not automatically appear under all four.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Example: for two notes carrying sha-lom, select note one, press Ctrl+L and type sha; press hyphen to move to note two, then type lom. If the sha vowel lasts through several notes, use underscore for the extension before moving to lom. The exact division is your musical decision. A lyric is attached to the written note onset; note pitch and duration still control the music.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Important distinction: MuseScore Studio can sing English and Latin typed lyrics with the separately installed Cantai library from MuseHub. That is NOT this offline choir button or a bundled voice. Cantai may use remote processing and requires separate installation and purchase; check privacy before using a confidential score. The synthetic choir in this fork sings wordless vowels even if you type words under the notes. Hebrew spelling or vowel marks are not a supported pronunciation engine here. A recording of someone singing the word is another separate source-audio workflow.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 16
                text: qsTrc("appshell", "3. Hear SATB without exporting a file")
                font.pixelSize: 20
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "On the normal Score page, find Hear / export. Choose All selected S/A/T/B or one voice only. Choose First 12 seconds for a quick check or Whole choir for the complete written passage, up to twenty minutes. Press Hear choir only. On Windows, the sound plays inside the app without first downloading a WAV; Stop choir ends it. A long passage can take time to prepare before it starts. Other platforms can save the WAV instead.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "If a part is missing or an instrument plays as a singer, open Map choir staves and check S, A, T and B beside their actual one-based staff numbers. In an initialized Voice Studio copy, open Choir tools to find that mapping instead. For the supplied Haneroth practical score the choir is on staves 7, 8, 9 and 10; the earlier staves are instruments. Uncheck a role to omit it, or choose a single singer in Hear / export. The mapping uses notes already written on those staves; it does not add or transpose notes.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 16
                text: qsTrc("appshell", "4. Save voices separately from the song")
                font.pixelSize: 20
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Press Export selected voices only as WAV… and pick a local filename. The WAV contains only the chosen S/A/T/B staves, with no flute, brass or other accompaniment mixed in. Choose All selected S/A/T/B for one choir-only file; choose one voice and export again if you want separate soprano, alto, tenor or bass files. The length choice controls listening only: export renders the whole choir up to twenty minutes. It does not change or save voice settings into the score.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "The usual Score Play button and ordinary File export use the score sound sources; they are not the same synthetic choir. There is no synchronized instrument-plus-synthetic-choir mix switch here. The choir preview and choir WAV are deliberately separate. The four vowel colors are experimental synthetic sounds, not four recorded human singers or a validated child voice.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 16
                text: qsTrc("appshell", "5. Optional advanced route: use your own recording")
                font.pixelSize: 20
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "Only use this route if you want to align a real source voice to notes. Save the original, then use the button below or File → Create Voice Studio copy (recorded voice)… to choose a different filename. The editable copy opens with a Voice Studio copy row. If you already have such a copy, use Open a score or copy…; ordinary Save a copy does not create those controls. The original remains unchanged.")
                wrapMode: Text.WordWrap
            }
            Button {
                text: qsTrc("appshell", "Create editable Voice Studio copy…")
                onClicked: voiceStudioGuideModel.createEditableCopy()
            }
            Label {
                Layout.fillWidth: true
                text: qsTrc("appshell", "In the copy, Import voice WAV… accepts local 16-bit PCM WAV, or Record voice captures a microphone on Windows. Select a written note; Source slice start/end are milliseconds in that audio. Tag selected note associates that segment with the note. Open Choir tools: staves, notes, export… to set the singer staves, clip offset, stretch and output pitch. Press Apply clip edit after changing those fields, before using Hear processed or exporting the processed choir; otherwise the old settings are used. Hear raw lets you compare the unprocessed source. These clip edits affect processed audio rather than rewriting the original written note. Save the copy if you want to reopen its tags and arrangement.")
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                Layout.bottomMargin: 28
                text: qsTrc("appshell", "Recorded-source rendering currently reuses one recording for the selected parts, with limited per-role filtering. A word in the lyric line alone is not the recorded sound; the source must actually contain the desired sung word if you want to hear it. Natural four-singer quality and automatic word singing are not established by this preview. Keep all score and audio files local and listen to each export before relying on it.")
                wrapMode: Text.WordWrap
            }
        }
    }
}
