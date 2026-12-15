# Visual SPC Player workspace

The Windows and web players use the same layout names and voice colors. ARAM addresses are hexadecimal. Time runs down the waterfalls from the newest data at the top. The spectrogram represents the stereo mix before playback volume.

## Layouts

- **Single** gives the current view the available space.
- **Analysis** adds an inspector alongside ARAM, Spectrogram, Voices, or DSP. Select a voice to follow its source number, BRR address, pitch, and envelope. **Locate BRR** centers the ARAM Map on the displayed address. **Trace in ARAM** enables voice-colored activity. **Show all** clears the selection. These actions leave the audio mix unchanged.
- **Split** shows ARAM and Spectrogram together. The ARAM Waterfall and Spectrogram share a time span. Each plot keeps its own horizontal scale and sampling controls. On narrow screens, the plots stack vertically.
- **Focus** gives the selected plot more space while keeping the playback controls available. Choose **Exit focus** or press Esc to restore the previous layout. On Windows, F11 also toggles Focus.

Use **View** for options specific to a plot. Global playback and display preferences belong in **Settings**. The library can float over the workspace or stay pinned beside it.

The spectrogram captures and analyzes audio while its plot is visible, including in Split. When the plot closes, it releases its history. Returning starts a new history from the current playback position.
