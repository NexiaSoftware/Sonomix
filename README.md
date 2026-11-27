<p align="center">
  <img src="assets/nexia_corporate.png" alt="NEXIA Independent Software Corporation" width="540">
</p>

<h1 align="center">Sonomix v1.0-beta by NEXIA</h1>

<p align="center">
  <b>Native, ultra-fast, and 100% open-source Soundboard, Real-Time Voice Changer & Waveform Editor for Linux (PipeWire / PulseAudio) built in C++17 & GTK3.</b>
</p>

<p align="center">
  <img src="assets/sonomix_preview.png" alt="Sonomix Interface Preview" width="780">
</p>

---

### About NEXIA
**NEXIA (Independent Software Corporation)** engineers lightweight, native C++ systems software, real-time low-latency audio tools, and high-performance desktop applications. No bloated browser wrappers, no telemetry, no subscriptions — pure native speed (~35 MB RAM).

---

### 1. Installation & First Launch

#### Automatic Install (Recommended)
Automatically detects your Linux distribution (**Ubuntu / Debian / Mint**, **Arch / Manjaro**, **Fedora**, or **Gentoo**), installs all required dependencies, compiles the Release binary, and adds **Sonomix** to your application menu:

```bash
git clone https://github.com
cd Sonomix
chmod +x install.sh && ./install.sh
```

After installation, launch **Sonomix** from your application menu (*Multimedia / Audio*) or run `sonomix` in any terminal.

#### Manual Build from Source
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j\$(nproc)
./build/Sonomix
```

---

### 2. Complete User Guide (How to Use Sonomix)

#### Step 1: Audio & Virtual Microphone Setup (`sonomix`)
1. Open the **Settings** tab in Sonomix and select your physical microphone in **Input Microphone** (e.g., USB mic or headset).
2. Make sure the top status toggle shows **Microphone: ON** (green).
3. Sonomix automatically creates a virtual microphone named **`sonomix`** in PipeWire / PulseAudio.
4. Open **Discord, OBS Studio, Steam, or your Web Browser** and set your input device (Microphone) to **`sonomix`**.
   * *Your teammates and audience will now hear both your processed voice and every soundboard track!*

#### Step 2: Playing Sounds & Setting Global Hotkeys
* **Add Sounds:** Click **Add Audio** (or place `.mp3`, `.wav`, `.ogg`, `.flac`, `.m4a` files into `~/Sonomix/sounds/`). Subfolders automatically become categories in the left sidebar.
* **Play / Pause / Stop:** Click **Play** on any track or click the row directly. Use the top transport controls to pause, resume, or stop all playback immediately.
* **Assign Hotkeys:** Click the **Bind** button next to any track, then press any key on your keyboard (e.g., `F1`–`F12`, `Num 1`–`Num 9`). Press **`Esc`** during binding to clear an existing hotkey.
* **Dual Volume Mixers:**
  * **Stream / Mic Volume:** Controls how loud sounds are sent into the virtual microphone for other people.
  * **Monitor / Local Volume:** Controls how loud you hear sounds in your own headphones.

#### Step 3: Per-Track Audio FX & Context Menu
* Click the **`FX`** button on any track (or **Right-Click** the track row → *Track Settings*) to open the built-in equalizer and speed panel inside the main window:
  * **Track Gain:** Boost quiet memes or tame loud audio files individually.
  * **Bass Boost & Treble:** Enhance low-end bass or vocal clarity per track.
  * **Playback Speed / Pitch:** Speed up or slow down any sound (`0.5x` to `1.5x`).
* **Rename or Delete:** **Right-Click** any track to rename the audio file directly on disk (preserving its extension and hotkeys) or delete it.

#### Step 4: Built-In Visual Waveform Editor
Click **`Edit`** on any sound to open the non-destructive Waveform Studio:
* **Click-to-Seek:** Click anywhere on the waveform to jump to that exact timestamp.
* **Live Playhead Cursor:** Watch the real-time cursor and millisecond timer track playback.
* **Trim & Fade:** Set exact **Start** and **End** trim points, add smooth **Fade In / Fade Out** transitions, preview your edits, and save as a new `.wav` clip.

#### Step 5: Real-Time Voice Changer & Recorder
* Switch to the **Voice Changer** tab to modulate your voice live:
  * **Pitch Shifter:** Smoothly shift your voice deeper or higher in real time.
  * **Robot Effect:** Enable hardware-style ring modulation.
  * **Noise Gate:** Automatically silence background keyboard clicks and room hum between phrases.
  * **Hear Myself (Self-Monitor):** Toggle low-latency headphone monitoring to hear how your voice sounds to others.
* **Built-In Recorder:** Record new clips directly from your microphone or desktop system audio straight into your soundboard library.

---

### 3. Troubleshooting

#### Global Hotkeys on Wayland
* Under **X11** and **XWayland**, global hotkeys work out of the box across all windows.
* Under pure **Wayland** sessions (GNOME / KDE Wayland), background key capture requires kernel `input` group permissions (`/dev/input/event*`). To enable system-wide hotkeys on Wayland, add your user to the `input` group and re-login:
  ```bash
  sudo usermod -aG input \$USER
  ```

#### Gentoo / Pure-ALSA Browsers (Chrome / Chromium without PulseAudio)
On standard distributions (**Ubuntu, Debian, Arch, Fedora, Mint**), browsers detect **`sonomix`** automatically via PipeWire/PulseAudio. If your browser is compiled with an **ALSA-only** audio backend, load the kernel loopback module so the virtual device appears in `/proc/asound/cards`:
```bash
sudo modprobe snd-aloop enable=1 index=3 id=sonomix
```

---
<p align="center">
  <sub>Engineered with precision by <b>NEXIA — Independent Software Corporation</b></sub>
</p>
