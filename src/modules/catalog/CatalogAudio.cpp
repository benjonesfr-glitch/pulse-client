#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

namespace {

void addModule(ModuleManager& modules, std::string& error, ModuleDef def) {
    modules.registerModule(std::move(def), &error);
}

} // namespace

// Domain catalog: Audio (expansion spec section 29) and Click Sounds.
// Every entry here is presentation/audio only and therefore Green. Volume
// settings use 0-100 ranges; speed and pitch controls use percentages and
// semitones respectively.
void registerCatalogAudio(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) { addModule(modules, error, std::move(def)); };

    add(module("audio.master-volume", "Master Volume",
        "Overall output gain applied to all game audio. 0 mutes output; 100 passes the game's own mix through unchanged.",
        Category::Audio, Classification::Green, true,
        {intSetting("volume", "Master Volume", 100, 0, 100, 1, "%", "Linear percentage, 0-100.")},
        {"audio", "volume", "master"}));

    add(module("audio.music-volume", "Music Volume",
        "Volume for level and menu music relative to the master volume. 0 mutes music only; 100 leaves the music channel unchanged.",
        Category::Audio, Classification::Green, true,
        {intSetting("volume", "Music Volume", 80, 0, 100, 1, "%", "Linear percentage, 0-100.")},
        {"audio", "volume", "music"}));

    add(module("audio.sfx-volume", "Sound Effects Volume",
        "Volume for gameplay and interface sound effects relative to the master volume. 0 mutes effects only; 100 leaves the effects channel unchanged.",
        Category::Audio, Classification::Green, true,
        {intSetting("volume", "Effects Volume", 80, 0, 100, 1, "%", "Linear percentage, 0-100.")},
        {"audio", "volume", "sfx", "effects"}));

    add(module("audio.volume-boost", "Volume Boost",
        "Additional output gain above the game's normal mix ceiling. Boosted peaks can clip because the game mixer itself is not changed; use the limiter to catch overshoot.",
        Category::Audio, Classification::Green, false,
        {intSetting("percent", "Boost", 100, 100, 200, 5, "%", "100% is unity gain; 200% doubles output amplitude.")},
        {"audio", "gain", "boost", "loudness"}));

    add(module("audio.balance", "Stereo Balance",
        "Shift output between left and right channels. Negative values favour the left channel; positive values favour the right.",
        Category::Audio, Classification::Green, false,
        {intSetting("percent", "Balance", 0, -100, 100, 5, "%", "-100 is all left, 0 is centred, +100 is all right.")},
        {"audio", "balance", "pan", "stereo"}));

    add(module("audio.mute-unfocused", "Mute When Unfocused",
        "Mute PULSE-controlled and game audio while the game window is not focused, then restore the previous levels on focus.",
        Category::Audio, Classification::Green, false,
        {boolSetting("fade", "Fade Out", true, "Fade to silence over the configured fade time instead of cutting abruptly."),
         boolSetting("pause-music", "Pause Music", false, "Pause playback instead of only muting.")},
        {"audio", "mute", "focus"}));

    add(module("audio.buffer-size", "Audio Buffer Size",
        "Requested mixer buffer length in samples. Smaller buffers reduce output latency but are more likely to underrun on busy systems; unsupported sizes are ignored by the audio backend.",
        Category::Audio, Classification::Green, false,
        {choiceSetting("samples", "Buffer Size", {"128", "256", "512", "1024", "2048"}, "512"),
         intSetting("underrun-limit", "Underrun Guard", 5, 1, 50, 1, "events", "Fall back to the next larger buffer after this many underruns in one minute.")},
        {"audio", "latency", "buffer"}));

    add(module("audio.sample-rate", "Output Sample Rate",
        "Preferred output sample rate; the audio backend resamples game audio when it differs from the device's native rate. Unsupported rates fall back to the device default.",
        Category::Audio, Classification::Green, false,
        {choiceSetting("rate", "Sample Rate", {"44100 Hz", "48000 Hz"}, "48000 Hz")},
        {"audio", "sample rate", "quality"}));

    add(module("audio.mono-downmix", "Mono Downmix",
        "Sum left and right channels into mono for single-speaker or single-ear playback. Does not alter the game's stored audio assets.",
        Category::Audio, Classification::Green, false,
        {boolSetting("equal-power", "Equal-Power Mix", true, "Use equal-power summing to keep perceived loudness close to the stereo mix.")},
        {"audio", "mono", "downmix", "accessibility"}));

    add(module("audio.equalizer", "Graphic Equalizer",
        "Apply a preset tone curve to the final mix. Presets are fixed curves; Custom exposes low, mid and high gain sliders in decibels.",
        Category::Audio, Classification::Green, false,
        {choiceSetting("preset", "Preset", {"Flat", "Bass Boost", "Treble Boost", "Vocal", "Custom"}, "Flat"),
         floatSetting("low-gain", "Low Gain", 0.0, -12.0, 12.0, 0.5, "dB", "Used when the preset is Custom."),
         floatSetting("mid-gain", "Mid Gain", 0.0, -12.0, 12.0, 0.5, "dB", "Used when the preset is Custom."),
         floatSetting("high-gain", "High Gain", 0.0, -12.0, 12.0, 0.5, "dB", "Used when the preset is Custom.")},
        {"audio", "equalizer", "eq", "tone"}));

    add(module("audio.limiter", "Peak Limiter",
        "Catch samples above the output ceiling so volume boost and click sounds do not clip. Transparent below the ceiling.",
        Category::Audio, Classification::Green, false,
        {floatSetting("ceiling", "Output Ceiling", -1.0, -12.0, 0.0, 0.5, "dB", "Maximum peak level passed to the device."),
         floatSetting("release-ms", "Release Time", 50.0, 5.0, 500.0, 5.0, "ms")},
        {"audio", "limiter", "clipping", "headroom"}));

    add(module("audio.music-speed", "Music Speed",
        "Play music faster or slower than its authored tempo. Values below 100% slow playback; above 100% speed it up. Pitch changes with speed unless time-stretch is enabled.",
        Category::Audio, Classification::Green, false,
        {floatSetting("percent", "Playback Speed", 100.0, 25.0, 200.0, 5.0, "%", "100% is authored tempo."),
         boolSetting("affect-menu", "Include Menu Music", false)},
        {"audio", "music", "speed", "tempo"}));

    add(module("audio.music-pitch", "Music Pitch",
        "Transpose music by a number of semitones without changing its tempo. 0 leaves the authored pitch unchanged; +12 is one octave up.",
        Category::Audio, Classification::Green, false,
        {floatSetting("semitones", "Transpose", 0.0, -12.0, 12.0, 0.5, "semitones", "Half-semitone steps are supported."),
         boolSetting("affect-menu", "Include Menu Music", false)},
        {"audio", "music", "pitch", "transpose"}));

    add(module("audio.music-time-stretch", "Time Stretch",
        "Preserve pitch while music speed differs from 100%. Time-stretching trades a small amount of transient sharpness for unchanged key; leave off for the cleanest pitch-shifted playback.",
        Category::Audio, Classification::Green, false,
        {choiceSetting("quality", "Stretch Quality", {"Fast", "Balanced", "High"}, "Balanced"),
         intSetting("frame-ms", "Analysis Window", 20, 10, 60, 5, "ms", "Larger windows track pitch more steadily at the cost of latency.")},
        {"audio", "music", "time stretch", "pitch"}));

    add(module("audio.ui-sounds", "Interface Sounds",
        "Play short PULSE feedback sounds for menu open, module toggle and confirmation. Independent of click-pack sounds.",
        Category::Audio, Classification::Green, true,
        {intSetting("volume", "Interface Volume", 60, 0, 100, 1, "%", "Linear percentage, 0-100."),
         boolSetting("on-toggle", "Module Toggle Sound", true),
         boolSetting("on-panel", "Panel Open Sound", false)},
        {"audio", "ui", "menu", "feedback"}));

    add(module("audio.peak-meter", "Output Peak Meter",
        "Display the current and held peak output level in dBFS as an informational readout. Measurement only; never modifies audio.",
        Category::Audio, Classification::Green, false,
        {floatSetting("floor", "Meter Floor", -48.0, -60.0, -6.0, 3.0, "dB", "Lowest level drawn on the meter."),
         intSetting("hold-ms", "Peak Hold", 1500, 200, 5000, 100, "ms")},
        {"audio", "meter", "peak", "information"}));

    add(module("audio.fade-time", "Volume Fade Time",
        "Duration used when PULSE fades volume changes such as mute-on-focus and profile switches. Zero applies changes instantly and can produce an audible step.",
        Category::Audio, Classification::Green, true,
        {intSetting("ms", "Fade Duration", 250, 0, 2000, 25, "ms")},
        {"audio", "fade", "volume"}));

    // --- Click Sounds -------------------------------------------------------

    add(module("clicksound.enable", "Click Sounds",
        "Play a click sample when a configured input is pressed. The built-in Default pack is a silent placeholder; install a pack under the PULSE save directory clickpacks/ or import one. Presentation only.",
        Category::ClickSounds, Classification::Green, false,
        {boolSetting("keyboard", "Keyboard Inputs", true, "Include keyboard and keybind presses."),
         boolSetting("mouse", "Mouse Inputs", true, "Include mouse button presses."),
         choiceSetting("source", "Input Source", {"Keyboard", "Mouse", "Both"}, "Both")},
        {"click sounds", "clicks", "input", "audio"}));

    add(module("clicksound.trigger", "Click Trigger Timing",
        "Choose whether clicks play on press, on release, or both. Release clicks use their own volume so press and release remain distinguishable.",
        Category::ClickSounds, Classification::Green, false,
        {choiceSetting("timing", "Trigger", {"Press", "Release", "Both"}, "Press")},
        {"click sounds", "trigger", "press", "release"}));

    add(module("clicksound.pack", "Active Click Pack",
        "Select which click pack slot is active. Slots are populated from the PULSE save directory clickpacks/ (manifest click-pack.json with per-key samples); an empty slot stays silent rather than falling back to another pack.",
        Category::ClickSounds, Classification::Green, false,
        {choiceSetting("slot", "Pack Slot", {"Default", "Pack Slot 1", "Pack Slot 2", "Pack Slot 3", "Pack Slot 4"}, "Default")},
        {"click sounds", "pack", "selection"}));

    add(module("clicksound.volume", "Click Volume",
        "Playback volume for press clicks. 0 silences press clicks while leaving release clicks at their own volume; 100 is full sample level before master volume.",
        Category::ClickSounds, Classification::Green, true,
        {intSetting("volume", "Press Click Volume", 80, 0, 100, 1, "%", "Linear percentage, 0-100.")},
        {"click sounds", "volume"}));

    add(module("clicksound.release-volume", "Release Click Volume",
        "Playback volume for clicks triggered on key or button release. Only audible when the trigger timing includes Release.",
        Category::ClickSounds, Classification::Green, false,
        {intSetting("volume", "Release Click Volume", 70, 0, 100, 1, "%", "Linear percentage, 0-100.")},
        {"click sounds", "volume", "release"}));

    add(module("clicksound.speed", "Click Speed",
        "Playback rate for click samples as a percentage of authored speed. Values below 100% deepen and lengthen the sample; above 100% shorten and brighten it.",
        Category::ClickSounds, Classification::Green, false,
        {floatSetting("percent", "Playback Speed", 100.0, 25.0, 300.0, 5.0, "%", "100% is the sample's authored rate.")},
        {"click sounds", "speed"}));

    add(module("clicksound.pitch", "Click Pitch",
        "Transpose click samples in semitones. Positive values raise pitch; negative values lower it. Pitch and speed both affect playback rate; the later stage wins when both are set.",
        Category::ClickSounds, Classification::Green, false,
        {floatSetting("semitones", "Transpose", 0.0, -12.0, 12.0, 0.5, "semitones")},
        {"click sounds", "pitch"}));

    add(module("clicksound.pitch-variation", "Click Pitch Variation",
        "Randomise click pitch within a symmetric range on every trigger so repeated clicks do not sound identical. Zero disables variation.",
        Category::ClickSounds, Classification::Green, false,
        {floatSetting("semitones", "Variation Range", 0.0, 0.0, 6.0, 0.25, "semitones", "Maximum deviation applied in either direction.")},
        {"click sounds", "pitch", "random", "variation"}));

    add(module("clicksound.speed-variation", "Click Speed Variation",
        "Randomise click playback speed within a symmetric range on every trigger. Zero disables variation.",
        Category::ClickSounds, Classification::Green, false,
        {floatSetting("percent", "Variation Range", 0.0, 0.0, 50.0, 1.0, "%", "Maximum percentage deviation applied in either direction.")},
        {"click sounds", "speed", "random", "variation"}));

    add(module("clicksound.offset-ms", "Click Timing Offset",
        "Shift click playback earlier or later relative to the input event to compensate for measured audio output latency. Positive values play later; negative values play earlier where the backend allows scheduling.",
        Category::ClickSounds, Classification::Green, false,
        {intSetting("ms", "Offset", 0, -100, 100, 1, "ms")},
        {"click sounds", "latency", "offset", "sync"}));

    add(module("clicksound.max-voices", "Maximum Simultaneous Clicks",
        "Upper bound on click samples playing at once. When the limit is reached the oldest voice is released first so rapid presses never stack without limit.",
        Category::ClickSounds, Classification::Green, false,
        {intSetting("voices", "Voices", 4, 1, 16, 1, "voices")},
        {"click sounds", "voices", "polyphony"}));

    add(module("clicksound.editor", "Click Pack Editor",
        "Open the in-client click pack editor to assign samples to keys, preview entries, trim durations and label a pack before saving it to clickpacks/. The PULSE overlay hosts the editor panel.",
        Category::ClickSounds, Classification::Green, false,
        {choiceSetting("layout", "Editor Layout", {"List", "Keyboard Grid"}, "Keyboard Grid"),
         boolSetting("preview-on-select", "Preview On Select", true, "Play the highlighted sample when an entry is selected."),
         boolSetting("show-waveform", "Show Waveform", true, "Draw a compact amplitude preview for the selected sample.")},
        {"click sounds", "editor", "pack", "authoring"}));

    add(module("clicksound.import", "Import Click Pack",
        "Import a click-pack manifest (click-pack.json) and its referenced samples into the PULSE save directory clickpacks/. Validation rejects manifests with unsupported versions, missing sample files or malformed entries.",
        Category::ClickSounds, Classification::Green, false,
        {choiceSetting("conflict", "On Existing Pack", {"Create Copy", "Overwrite", "Skip"}, "Create Copy", "How an import handles a pack id that already exists."),
         boolSetting("validate-samples", "Validate Sample Files", true, "Verify every referenced sample exists and decodes before completing the import.")},
        {"click sounds", "import", "pack", "library"}));

    add(module("clicksound.export", "Export Click Pack",
        "Export the active click pack to the PULSE exports directory as a manifest, optionally bundling sample files so the pack can be moved to another install.",
        Category::ClickSounds, Classification::Green, false,
        {choiceSetting("format", "Format", {"JSON", "Folder Copy"}, "JSON", "JSON writes a single self-contained manifest; Folder Copy writes json plus sample files."),
         boolSetting("include-samples", "Include Samples", true, "Bundle referenced audio samples alongside the manifest.")},
        {"click sounds", "export", "pack", "library"}));

    add(module("clicksound.normalize", "Normalise Imported Samples",
        "Bring imported click samples to a common peak level while keeping their relative dynamics. Does not overwrite source files; processing applies to the imported copy only.",
        Category::ClickSounds, Classification::Green, false,
        {floatSetting("target-db", "Target Peak", -1.0, -12.0, 0.0, 0.5, "dB"),
         boolSetting("preserve-relative", "Preserve Relative Levels", true, "Scale a pack's samples by one shared gain rather than normalising each individually.")},
        {"click sounds", "normalize", "import", "audio"}));

    add(module("clicksound.trim", "Trim Imported Samples",
        "Trim leading and trailing silence from imported click samples using an amplitude threshold so clicks respond with minimal delay. Trimmed length is capped so long ambient tails are never silently shortened.",
        Category::ClickSounds, Classification::Green, false,
        {intSetting("threshold-db", "Silence Threshold", -45, -80, -20, 5, "dB"),
         intSetting("max-trim-ms", "Maximum Trim", 200, 0, 1000, 10, "ms", "Upper bound removed from each end of a sample.")},
        {"click sounds", "trim", "silence", "import"}));
}

} // namespace pulse::catalog
