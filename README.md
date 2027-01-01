# musiK

A folder-based music player for big local collections, with internet radio, built with C++ and Qt6 for Linux.

Your files and folders are the library. There is no database to index: pick your music folders, play a folder (middle-click it, or right-click → Play) and musiK builds the playlist from it.

## Features

- **Folders as the library.** Browse your collection as a tree, with a filter that only appears when you need it (Ctrl+F).
- **Internet radio.** Stations live right in the tree, in folders, sorted by name. Add, edit and remove them with a right-click. Bitrates are learned automatically, and a log of the songs a station has played is kept, with the station name. Right-click a song in the log to search for it on Spotify or the web, or copy the title.
- **Picks up where you left off.** musiK remembers the track and position you were at, and the next track after "Stop after current".
- **Good sound.** Gapless playback, crossfade with MixRamp, a graphic and parametric equalizer with AutoEq presets, and ReplayGain read from your files' tags.
- **One playlist or many.** Use tabs for several playlists, or switch to a single playlist and keep the screen simple.
- **The usual things, done properly.** CUE sheets, a tag editor, cover art, a waveform in the seek bar, and MPRIS media control.
- **Looks native on KDE.** Icons and fonts come from your desktop theme, with as few buttons as possible.

Linux and Qt 6 only. It is also small: about 29,000 lines of code, roughly 30% less than mpz.

## Build (Debian / Ubuntu)

    sudo apt install build-essential cmake git qt6-base-dev qt6-multimedia-dev libqt6svg6-dev
    git clone https://github.com/theenduser/musiK.git
    cd musiK
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    ./build/musik

To make a .deb package, run this after building:

    cd build && cpack
    sudo apt install ./musik_*.deb

## Credits

- **mpz.** musiK started from [mpz](https://github.com/olegantonyan/mpz) by Oleg Antonyan (version 2.1.10) and has been developed independently since. Many thanks to the original author for the solid base.
- **Claude.** Much of the code written since the fork comes from [Claude](https://claude.ai), Anthropic's AI assistant, working with Stijn (theenduser). Stijn decides what musiK should be and tests every change on his own machine. Claude writes the patches: the radio features, the playlist and menu changes, and the removal of code the player no longer needs. Claude cannot compile or run musiK itself, so nothing lands until Stijn has built it and tried it.

## License

GPL-3.0. See `license.txt`.

The radio icon is from the KDE Breeze icon theme (LGPL-3.0-or-later).

The app icon is adapted from the Papirus icon theme (GPL-3.0).
