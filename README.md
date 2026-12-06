# OffBeat

Download playlists, albums, and tracks from **Spotify**, **YouTube**, and **YouTube Music** in the highest available audio quality.

Built for the [Omarchy](https://omarchy.org) desktop with C++ and Qt Quick: single window, keyboard-first, live light/dark theme and language switching, and zero API keys or logins required.

![OffBeat dark theme](docs/screenshot.png)

## Features

- **No API keys or sign-in**: paste any public link from Spotify, YouTube, or YouTube Music and inspect the full track list immediately.
- **Direct & smart matching**: YouTube and YouTube Music tracks download directly from their exact URL; Spotify tracks are matched automatically on YouTube via `yt-dlp`.
- **Highest audio quality**: extracts the best native audio stream (`Opus`) without extra lossy re-encoding by default, or converts to **FLAC**, **M4A**, or **MP3 (320k)**.
- **Clean metadata & folder organization**: tags each file with `title`, `artist`, `album`, and `track` number, saving playlists neatly under `~/Music/<Playlist Name>` (or any folder chosen via the native desktop portal).
- **Resumable downloads**: skips tracks that already exist in the destination folder and lets you retry only failed tracks with one key (`R`).
- **Omarchy native**: follows your desktop theme (light and dark), Hyprland window rounding, and desktop language live (`en`, `pt-BR`, `pt`, `da`, `ar` with RTL layout).

## Supported links

| Service | Supported formats |
| --- | --- |
| **Spotify** | `open.spotify.com/playlist/...`, `/album/...`, `/track/...`, `/intl-*/...`, `spotify:playlist:...`, `spotify.link/...` |
| **YouTube** | `youtube.com/playlist?list=...`, `watch?v=...`, `watch?v=...&list=...`, `youtu.be/...`, `m.youtube.com/...` |
| **YouTube Music** | `music.youtube.com/playlist?list=...`, `music.youtube.com/watch?v=...&list=...` (mixes capped at 50 tracks), `/browse/...` |

## Audio formats

| Format | Extension | Notes |
| --- | --- | --- |
| **Opus (Best)** *(default)* | `.opus` | Best native YouTube audio stream with no extra lossy transcoding |
| **FLAC (Lossless)** | `.flac` | Lossless container output via `ffmpeg` |
| **M4A (AAC)** | `.m4a` | Wide compatibility across Apple and mobile players |
| **MP3 (320k)** | `.mp3` | Maximum VBR/CBR quality MP3 for legacy players |

## Requirements

- **Build**: `cmake` (>= 3.21), `make`, a C++17 compiler (`gcc` or `clang`)
- **Runtime**: `qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-wayland`, `yt-dlp`, `ffmpeg`

### Install dependencies on Omarchy

```bash
omarchy-pkg-add base-devel cmake qt6-base qt6-declarative qt6-svg qt6-wayland yt-dlp ffmpeg
```

### Install dependencies on Arch Linux

```bash
sudo pacman -S --needed base-devel cmake qt6-base qt6-declarative qt6-svg qt6-wayland yt-dlp ffmpeg
```

## Download and installation

### 1. Clone the repository

```bash
git clone https://github.com/<your-username>/offbeat.git
cd offbeat
```

### 2. Build and run tests

```bash
bin/build
bin/test
```

### 3. Install

Install for your user (adds `offbeat` to `~/.local/bin` and registers the icon and `.desktop` entry so it appears in the Omarchy app launcher via `Super + Space`):

```bash
cmake --install build --prefix ~/.local
```

> **Note:** Make sure `~/.local/bin` is in your `PATH` (it is already configured by default on Omarchy).

To install system-wide instead:

```bash
sudo cmake --install build --prefix /usr/local
```

### Updating

```bash
git pull
bin/build
cmake --install build --prefix ~/.local
```

### Uninstalling

```bash
xargs rm < build/install_manifest.txt
```

## Usage

1. Launch **OffBeat** from the app launcher (`Super + Space`) or from a terminal:
   ```bash
   offbeat
   ```
   You can also pass a link directly on the command line to load it on startup:
   ```bash
   offbeat "https://open.spotify.com/playlist/37i9dQZF1EIYnX1H0s7VDv"
   offbeat "https://music.youtube.com/playlist?list=PLMC9KNkIncKtPzgY-5rmhvj7fax8fdxoj"
   ```
2. Paste a Spotify, YouTube, or YouTube Music link into the top bar and press `Enter` (or click **Load**).
3. Review the loaded track list and click rows (or press `X` / `A`) to choose which songs to download.
4. Pick your preferred audio format and destination folder (`~/Music/<Playlist Name>` by default).
5. Press `Space` (or click **Download**) to start downloading. Press `Space` again to cancel at any time, or `R` to retry any failed tracks.

## Keyboard shortcuts

Press `?` or `F1` inside OffBeat at any time to view the shortcuts overlay:

![OffBeat keyboard shortcuts](docs/screenshot-shortcuts.png)

| Key | Action |
| --- | --- |
| `Ctrl+L` | Focus and select the link field |
| `Enter` | Load the link (when the link field has focus) |
| `Space` | Start or cancel download |
| `Up` / `Down` | Move through the track list |
| `X` | Toggle the selected track |
| `A` | Select all or none |
| `O` / `Ctrl+O` | Choose download folder |
| `F` | Open download folder in the file manager |
| `R` | Retry failed tracks |
| `?` / `F1` | Show or hide the shortcuts overlay |
| `Escape` | Close an overlay or unfocus the link field |
| `Q` / `Ctrl+Q` | Quit (asks for confirmation if downloads are running) |

## Themes and languages

OffBeat adapts automatically to your Omarchy palette (both dark and light themes), Hyprland window corner radius, and language setting without restarting.

![OffBeat light theme](docs/screenshot-light.png)

Built-in translations: English (`en`), Portuguese (`pt-BR`, `pt`), Danish (`da`), and Arabic (`ar`, with full RTL mirroring).

## License

MIT License — see [LICENSE](LICENSE).
