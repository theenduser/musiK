# musiK

A folder-based music player for big local collections, built with C++ and Qt6 for Linux.

musiK started from [mpz](https://github.com/olegantonyan/mpz) by Oleg Antonyan (version 2.1.10) and has been developed independently since. Many thanks to the original author for the solid base.

## What's different from mpz

The interface has been reworked to look native on KDE and to stay out of your way. For example:

- Icons and fonts come from your desktop theme.
- A simpler layout with fewer buttons and no clutter.
- Filters that only show up when you need them (Ctrl+F).
- musiK remembers the track and position you left off at.

The code is Linux and Qt 6 only: MPD, macOS, Windows and Qt 5 support have been removed.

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

## License

GPL-3.0. See `license.txt`.

The radio icon is from the KDE Breeze icon theme (LGPL-3.0-or-later).

The app icon is adapted from the Papirus icon theme (GPL-3.0).
