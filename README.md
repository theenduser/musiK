# musiK

A folder-based music player for big local collections, built with C++ and Qt6.

musiK is a personal fork of [mpz](https://github.com/olegantonyan/mpz) by Oleg Antonyan. Your folders are the library: pick a folder, middle-click it, and a playlist is created from it. All credit for the player itself goes to the original author.

## What's different from mpz

- After "Stop after current track" ends playback, pressing play continues with the next track in the playlist instead of restarting the selected one.
- Renamed to musiK. The binary and the config folder (`~/.config/musik`) are called `musik`.
- The "Playback follows cursor" button is gone and the feature is switched off.
- The volume and output-device controls are removed (interface code and keyboard shortcuts); use the system volume instead.
- "Stop after current track" sits next to Stop, and the transport buttons are larger.
- MPD support is switched off at build time (`ENABLE_MPD_SUPPORT=OFF`); its source files remain in the repository but are not compiled.
- Common icons come from the system icon theme.

Everything else is inherited from mpz. See the [mpz project](https://github.com/olegantonyan/mpz) for its feature list and documentation.

## Build (Debian / Ubuntu)

```
sudo apt install build-essential cmake git qt6-base-dev qt6-multimedia-dev libqt6svg6-dev
git clone https://github.com/theenduser/musiK.git
cd musiK
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
./build/musik
```

The build uses little memory with `--parallel 2`. A higher job count can run out of RAM on smaller machines.

Developed and tested on Linux only. The Windows and macOS packaging files from mpz are still in the repository but untested.

## License

GPL-3.0, same as mpz. See `license.txt`.
