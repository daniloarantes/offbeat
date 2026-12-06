# Mixtape

![Mixtape](docs/screenshot.png)

Download playlists, albums, and tracks from Spotify, YouTube, and YouTube Music in the highest available audio quality.

## Features

- Paste any shared link from **Spotify** (`playlist`, `album`, `track`, `spotify:...`, `spotify.link/...`), **YouTube** (`playlist?list=...`, `watch?v=...`, `youtu.be/...`), or **YouTube Music** (`music.youtube.com/playlist?list=...`, mixes, tracks) — no API keys or login required.
- Inspect the track list and select or deselect individual songs before downloading.
- Downloads directly for YouTube / YouTube Music tracks and matches Spotify tracks on YouTube via `yt-dlp` and `ffmpeg` in **Opus (Best)**, **FLAC (Lossless)**, **M4A (AAC)**, or **MP3 (320k)** with title, artist, album, and track number metadata.
- Skips already downloaded tracks automatically and lets you retry failed tracks with one key.
- Follows the Omarchy desktop theme (light and dark), Hyprland window rounding, and system language live.

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| `Ctrl+L` | Focus the link field |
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
