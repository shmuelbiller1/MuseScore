# Beginner guide: written notes, words, and choir audio

This guide is also available inside the application at **Home → Choir guide**. You can use the synthetic wordless choir **without** making a Voice Studio copy or recording yourself. Work locally; keep your original score safe.

## What the three kinds of audio mean

| Control | What you hear/save | Does it use the typed lyric? | Does it include instruments? |
|---|---|---|---|
| Ordinary Score **Play** / standard File audio export with bundled sounds | The normal score sound sources (including their usual choir patch) | Lyrics are written/aligned; bundled choir patches do not automatically pronounce them | Yes, according to ordinary playback/mixer settings |
| **Cantai** selected as an optional MuseSounds voice | A separate, commercial lyric-singing sound, not this fork's wordless preview | Supports sung **English and Latin** lyrics | Can play in the score alongside other assigned instrument sounds; inspect its own export behavior separately |
| **Hear choir only** / **Export selected voices only as WAV…** | Newly synthesized **wordless** vowels at the written playback pitches and timing for mapped S/A/T/B staves | No pronunciation, even if words appear under the notes | **No**: only the chosen singer staves |
| **Voice Studio copy (recorded voice)** | Processed slices from your imported/recorded source voice assigned to written notes | Only if the source recording actually sings the words | The processed-choir export is separate from ordinary instrumental playback |

**Correction about MuseScore itself:** MuseScore Studio **does** support singing English lyrics through the optional **Cantai** library. With a compatible Studio version, install Cantai using MuseHub, then select a Cantai singer for each desired vocal part in the Mixer; the written lyrics are processed for playback. It is a **separate paid library**, not a built-in capability of the bundled choir patch and not included or automatically installed in this offline portable fork. The [MuseScore handbook](https://handbook.musescore.org/sound-and-playback/musesounds/online-sounds) describes remote-server processing for Online Sounds and notes that cached sections may play offline, but edits made offline require reprocessing. The [Cantai product page](https://www.musehub.com/muse-sounds/cantai) also advertises local rendering when the computer is fast enough. Do **not** assume a given installation will keep private scores local: confirm local-only behavior yourself before using a confidential manuscript. Cantai currently advertises English and Latin, not reliable Hebrew lyric singing.

The choir-only preview in this fork is **not** a switch that replaces the usual MuseScore Play sound or Cantai. There is currently **no synchronized synthetic-choir-plus-instruments mix** in these particular choir-only controls. The four synthetic vowel spectra differ, but they are not four sampled natural singers, and no child voice or Hebrew word pronunciation has been validated by listening.

## First use: hear the choir inside MuseScore

1. Open your editable `.mscz` or MusicXML with **Open a score or copy…**, or create a new score. Enter the correct pitches, rests and rhythms on separate Soprano, Alto, Tenor and Bass staves. Save a local score copy before editing an important original.
2. On the **Score** page, find the **Hear / export** strip. Choose **All selected S/A/T/B** for the four-part harmony, or **Soprano only**, **Alto only**, **Tenor only** or **Bass only** to isolate one part. A solo part must be mapped and included before it can sound.
3. Check the staff assignments. If names are not recognized, choose **Map choir staves…** and tick the parts you want. The numbers are **one-based positions from the top** of your score, *not* MIDI channels. On the supplied `Haneroth_Halolu_V10_2_Practical_Performance.mscz`, use **S=7, A=8, T=9, B=10**; staves 1–5 are instruments and staff 6 is a Solo Alto. Do not blindly use the first four staves.
4. Choose **First 12 seconds** to check the opening or **Whole choir (up to 20 minutes)** for the entire passage, then press **Hear choir only**. On Windows, audio plays within the app without first saving a file. Longer passages must be synthesized before playback begins, so the screen may pause briefly; **Stop choir** works once playback starts. On other platforms, export a WAV to listen in a local player.
5. This output contains only the mapped singer notes, follows repeats and score tempo, and uses the sounding pitch (including written ottava playback offsets). It does not edit or transpose the written score. If an unexpected instrument sounds, fix the staff mapping rather than changing a note's pitch.

## Save only the choir, or make separate voice files

1. Choose **All selected S/A/T/B**, then **Export selected voices only as WAV…** and pick a local `.wav` filename. This renders the whole selected choir, up to 20 minutes, regardless of the quick/whole listening choice. It does **not** put the instruments into this file.
2. For separate files, choose **Soprano only**, export `Soprano.wav`, then repeat for Alto, Tenor and Bass. Each file has the same score timeline (with silence before its first note) so it can be lined up with the others in an external editor. The app does not automatically mix these exports with the instrumental song.
3. If you want to hear the normal full score, use the ordinary MuseScore **Play** button. That is a different sound source. Saving a choir-only WAV does not change how the ordinary Play button sounds, and saving it does not write voice settings to your score.

## How a word under a note works

A **lyric** is notation attached to a particular singer's note, not a separate audio recording. A word may fit **one** note; a multi-syllable word can use **different syllables on different notes**; and one sustained syllable can span several notes. The pitches and lengths come from the notes, not from the spelling. For example:

- Two notes for **sha-lom**: select the first note and press **Ctrl+L**. Type `sha`, press the **hyphen** key to move to the next note and create the syllable dash, then type `lom`.
- A new word on the next note: press **Space** after finishing the current word, then type the new word.
- One syllable stretched over extra notes (melisma): press **underscore** in lyric entry to extend it. Check the resulting line under the notes. Press **Esc** when finished.
- Enter each part's words under its **own** staff if needed. Putting a lyric under the Soprano does not automatically place it under Alto, Tenor or Bass.

A word printed under a note indicates where the singer **starts that syllable**. It does **not** make *this fork's synthetic vowel renderer* say `sha`, `lom` or any other typed word. In the wordless SATB mode, you will hear a vowel at that note's pitch and duration whether or not a lyric is printed. By contrast, the optional Cantai sound can sing English or Latin typed lyrics when separately installed and configured. Hebrew characters and niqqud can remain in the score, but neither the wordless mode nor Cantai's documented language support establishes reliable sung Hebrew. Recording a person singing a word and assigning that actual source audio is separate from automatically synthesizing the word.

## Optional: work with a real voice recording

1. Save your original locally. Choose **File → Create Voice Studio copy (recorded voice)…** (or **Home → Choir guide → Create editable Voice Studio copy…**) and select a *different*, unused `.mscz` filename. This opens an editable copy with **Voice Studio copy:** under the tab. An ordinary Save a copy does not initialize these controls. Reopen an existing initialized copy directly instead of creating another one.
2. In the copy, use **Import voice WAV…** for a local 16-bit PCM WAV, or **Record voice** on Windows. Audio stays local and in the copied score. A recording is **not required** for the synthetic choir above.
3. Select one written note. Enter **Source slice (ms)** start and end times within your recording; press **Tag selected note**. These times select *recorded audio*, not beat positions. Inspect the waveform and audition **Hear raw** or **Hear processed** for a tagged note.
4. Open **Choir tools: staves, notes, export…**, map actual written staves and optionally edit a clip's offset (ticks), stretch (percent) and output MIDI. **Apply clip edit** changes processed audio, not the written note on the original score. **Save arrangement** stores settings in the copied score; **Export processed WAV…** saves the processed voice output separately. MP3 is available only when the build includes its encoder.
5. The current recorded-source renderer reuses one source voice for included parts and applies limited tonal filtering. It does not prove the sound of four natural singers. A lyric will only be audible as a word if the *recorded slice* itself contains that sung word.

## Markings and troubleshooting

- Use Palettes to add tempo, repeats and dynamics. A tempo marking continues until a later change; select a note to see effective BPM or choose **Tempo and BPM…**. A word such as *con moto* does not imply one universal BPM. `norm.` is a written return to ordinary loudness. The synthetic choir follows written dynamics; the recorded-source export has a separate **Follow written dynamics** option.
- **No sound or wrong part?** Check that the correct staff is ticked and named S/A/T/B; a selected role that has no mapped staff gives an error. Check the staff for written pitched notes. For the supplied score, the choir is 7–10, not the first four orchestral staves.
- **Only twelve seconds?** Switch the listening choice to **Whole choir**. The export is full-length regardless of this choice. **Stop choir** can stop playback but not the initial synchronous rendering; very long scores can take time to prepare.
- **Words appear but are not pronounced?** This is expected for the synthetic wordless preview. Lyric alignment and phoneme/syllable synthesis are different features.
- **Why does ordinary Play sound different?** It uses the normal score playback patches, not this optional synthetic choir. Use **Hear choir only** to hear the same synthetic source used for its WAV export.

Neither a successful build nor a pitch-frequency test establishes realistic child, tenor, bass, or four-singer sound. Listen on the target Windows machine before deciding whether the preview meets your needs.
