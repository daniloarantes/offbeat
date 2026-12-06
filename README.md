# Mixtape

![Mixtape](docs/screenshot.png)

Download shared Spotify playlists, albums, and tracks in the highest available audio quality from YouTube.

## Features

- Paste any shared Spotify link (`open.spotify.com/playlist/...`, `album/...`, `track/...`, `spotify:...`, or `spotify.link/...`) — no Spotify API keys or login required.
- Inspect the track list and select or deselect individual songs before downloading.
- Downloads the best available audio stream via `yt-dlp` and `ffmpeg` in **Opus (Best)**, **FLAC (Lossless)**, **M4A (AAC)**, or **MP3 (320k)** with title, artist, album, and track number metadata.
- Skips already downloaded tracks automatically and lets you retry failed tracks with one key.
- Follows the Omarchy desktop theme (light and dark), Hyprland window rounding, and system language live.

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| `Ctrl+L` | Focus the Spotify link field |
| `Space` | Start or cancel download |
| `Up` / `Down` | Move through the track list |
| `X` | Toggle the selected track |
| `A` | Select all or none |
| `O` / `Ctrl+O` | Choose download folder |
| `F` | Open download folder |
| `R` | Retry failed tracks |
| `?` / `F1` | Show or hide the shortcuts |
| `Q` / `Ctrl+Q` | Quit |

## Build and test

```bash
bin/build
bin/test
cmake --install build --prefix ~/.local
```

Runtime dependencies: `yt-dlp`, `ffmpeg`, `qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-wayland`.
