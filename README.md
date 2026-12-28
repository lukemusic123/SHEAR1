# SHEAR: asymmetric clipper

Clips the top and bottom of the wave with **different curves**. Uneven clipping adds even harmonics, which sound warm and tube-like. You can see exactly what the clipper is doing on the scope, the transfer curve and the harmonics display.

Formats: **VST3** and **Standalone** (Windows, Mac, Linux), plus **AU** on Mac. Mono and stereo.

---

## Easiest way: let GitHub build it for you

You do not need to install any compiler. GitHub builds the Windows, Mac and Linux versions on its own computers, for free (free without limits if the repository is **Public**).

1. Make a free account at **github.com**.
2. Click **+** (top right) > **New repository**. Name it `shear`, choose **Public**, leave everything else empty, click **Create repository**.
3. Unzip this project. On the new repository's page click **uploading an existing file**, then drag in **everything inside the Shear folder**, including the folder called `.github` (it starts with a dot, so on a Mac press **Cmd + Shift + .** in Finder to see it). Click **Commit changes**.
   - If `.github` will not upload: click **Add file > Create new file**, type `.github/workflows/build.yml` as the name (typing the slashes makes the folders), paste in everything from the file `build.yml` (it is also at `.github/workflows/build.yml` inside this project), and commit.
4. Click the **Actions** tab. A run called **Build Shear** starts by itself. It takes about 15 to 30 minutes. Green tick = done. (You can start it again any time with **Run workflow**.)
5. Click the finished run and scroll to **Artifacts** at the bottom. Download `Shear-Windows` or `Shear-macOS`. Unzip it, and inside is another zip: unzip that, and read `INSTALL.txt`.
6. **Optional, for a nice permanent download page:** click **Releases > Draft a new release**, type `v0.1.0` in the tag box and choose **Create new tag**, click **Publish release**. A few minutes later the Windows, Mac and Linux zips appear on that release, and you can send the link to anyone.

If a build shows a red cross, click it, open the step that failed, copy the last 30 lines of red text and send them to me or your AI helper.

**Mac note:** the plugin is not signed with a paid Apple developer account, so macOS blocks it until you run one Terminal line. It is in `INSTALL.txt`. The only way around that is Apple's paid developer programme.

---

## Build it

You need three free things: a C++ compiler, **CMake** (3.22 or newer) and **Git**. The first configure downloads JUCE (about 100 MB), so you need internet then.

### Windows

1. Install **Visual Studio 2022 Community** and tick *Desktop development with C++*.
2. Install **CMake** (cmake.org, tick "add to PATH") and **Git** (git-scm.com).
3. Unzip this folder, open **Developer PowerShell for VS 2022** in it, and run:

```
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release --target Shear_VST3 Shear_Standalone
```

The first build takes 5 to 15 minutes. Your files end up in:

```
build\Shear_artefacts\Release\VST3\Shear.vst3
build\Shear_artefacts\Release\Standalone\Shear.exe
```

Copy `Shear.vst3` into `C:\Program Files\Common Files\VST3`, then rescan plugins in your DAW.

### Mac

1. Install **Xcode** from the App Store and open it once (so it finishes setting up).
2. Install CMake and Git. With Homebrew: `brew install cmake git`.
3. In Terminal, in this folder:

```
cmake -B build -G Xcode
cmake --build build --config Release --target Shear_VST3 Shear_AU Shear_Standalone
```

Your files end up in `build/Shear_artefacts/Release/`. Copy them to:

| File | Where it goes |
| --- | --- |
| `VST3/Shear.vst3` | `~/Library/Audio/Plug-Ins/VST3` |
| `AU/Shear.component` | `~/Library/Audio/Plug-Ins/Components` |

The build is universal (Apple Silicon and Intel) and needs macOS 10.15 or later.

### Copy automatically

Add `-DSHEAR_COPY_AFTER_BUILD=ON` to the first `cmake` command and each build copies the plugin into your system plugin folder. On Windows the terminal then has to be "Run as administrator".

### Linux

```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target Shear_VST3 Shear_Standalone
```

You need the usual JUCE system libraries (X11, ALSA, FreeType, OpenGL dev packages). See the JUCE docs for the list for your distro.

---

## What the controls do

| Control | What it does |
| --- | --- |
| **Positive Peaks: Ceiling** | The highest level the top half of the wave can reach. |
| **Hardness** | How sharp the corner is where the wave meets the ceiling. 100% is a brick wall, low is a soft knee. |
| **Shape** | 0% is a soft tanh-like curve, 50% is a plain clip, 100% folds the wave back down above the ceiling. |
| **Negative Peaks** | The same three controls for the bottom half. Make them differ from the top half for even harmonics. |
| **Skew** | Pushes the wave up or down before clipping, so one half clips earlier. Another way to make the clipping uneven. A DC filter removes the offset afterwards. |
| **Drive** | How hard the signal hits the clipper (0 to 24 dB). |
| **Output** | Level after clipping. |
| **Mix** | Dry/wet. The dry signal is delay-matched, so it does not comb-filter. |
| **Delta Listen** | You hear only what the clipper is removing. |
| **Auto Gain** | Keeps the output as loud as the input, so you judge the tone and not the volume. |
| **DC Filter** | 10 Hz high-pass that removes the DC offset from Skew. |
| **Loudness Target** | Drive is set automatically to reach a target loudness (drag or scroll the chip to change it). Auto Gain is switched off while it is on. This is an approximate short-term LUFS reading. |
| **Oversampling** | 2x to 16x. Higher is cleaner (less aliasing) but uses more CPU. |
| **Linear Phase / Low Latency** | Linear phase is the cleanest. Low latency uses cheaper filters with less delay. |
| **A / B** | Two sets of settings to compare. They are not saved with your project. |
| **Bypass** | The plugin's delay is kept, so nothing shifts in time. |

On the scope and curve you can **drag the dots** to set the ceilings directly. Hold **Shift** while dragging a knob for fine control. Double-click a knob to reset it. Resize the window by dragging the bottom-right corner.

The scope and the harmonics display read the **left channel**. The harmonics display only makes sense for a steady pitched note.

---

## Things worth knowing

- **Peaks can go slightly over the ceiling (up to about 1 dB).** The output is band-limited by the oversampling filters, so a hard-clipped wave rings a little at the corners. This is physics, not a bug, and every oversampled clipper does it. If you need a true ceiling, put a limiter after it.
- **Latency.** Linear phase adds about 49 to 67 samples depending on the oversampling setting, and low latency adds 4 to 6. Your DAW compensates for this automatically.
- **Tested** on Linux: the DSP has 37 automatic checks (`ShearTests`) and the VST3 passes pluginval at strictness 5. **The Windows and Mac builds have not been tried yet.** If a build fails, copy the error message to your AI helper.

## Check the maths yourself

```
cmake --build build --target ShearTests
./build/ShearTests          (Windows: build\Release\ShearTests.exe)
```

Prints one line per check and ends with `0 failed` when everything is fine.

## Licences

- **JUCE** is downloaded automatically. JUCE 8 is dual-licensed: AGPLv3, or a commercial licence (there is a free tier for small projects). Before you share or sell Shear, read the current licence terms at **juce.com** and pick the one that fits.
- **JetBrains Mono** (the font inside the plugin) is under the SIL Open Font License. The licence text is in `Assets/`.
- VST is a trademark of Steinberg Media Technologies GmbH.

## Layout of the code

```
.github/workflows/ GitHub builds the plugin for Windows, Mac and Linux
packaging/         install notes and the script that collects the finished files
Source/DSP/        the clipper engine (no GUI code, fully tested)
Source/UI/         look and feel, knobs, scope, curve, harmonics, meters
Source/            plugin processor, editor, parameters, factory presets
tests/             DSP checks
tools/             renders the window to a PNG (no DAW needed)
Assets/            font files
```
