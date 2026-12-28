## [1.0.0] - 2026-12-28

musiK is a fork of mpz 2.1.10, developed independently since.

### Added

- Native KDE look: icons and fonts come from the desktop theme, with flat buttons and a simpler layout
- One Play/Pause button, Shuffle and Normal toggle buttons, and Stop after current track on the Stop button (right-click)
- Waveform of the selected track in the seek bar while nothing is playing, and there is always a selected track
- Remembers the playing track and position when closed
- Library and track filters appear on demand (Ctrl+F filters the active pane)
- Bit depth in the status line

### Changed

- After "Stop after current track", Play continues with the next track
- Packaging: a .deb built with `cpack`

### Removed

- MPD, macOS, Windows and Qt 5 support
- Volume and output-device controls, "Playback follows cursor", the update checker
