#ifndef LOCAL_H
#define LOCAL_H

#include "storage.h"
#include "singleinstanceguard.h"
#include "playlist/playlist.h"
#include "eq/eqprofile.h"
#include "eq/eqdevicesettings.h"

#include <QByteArray>
#include <QMap>

namespace Config {
  class Local : public SingleInstanceGuard<Local> {
  public:
    explicit Local();

    bool sync();

    bool saveWindowGeometry(const QByteArray &v);
    QByteArray windowGeomentry() const;

    bool saveWindowState(const QByteArray &v);
    QByteArray windowState() const;

    bool saveSplitterSizes(const QList<int> &list);
    QList<int> splitterSizes() const;

    bool radioEnabled() const;
    bool saveRadioEnabled(bool v);
    bool playlistsEnabled() const;
    bool savePlaylistsEnabled(bool v);
    bool statusBarMode() const;
    bool saveStatusBarMode(bool v);

    bool disableQhotkey() const;
    bool saveDisableQhotkey(bool v);


    QList<std::shared_ptr<Playlist::Playlist>> playlists() const;
    bool savePlaylists(QList<std::shared_ptr<Playlist::Playlist>> &list);

    int currentPlaylist() const;
    bool saveCurrentPlaylist(int idx);

    // Music folders on a network share are not supported, so they are left out here.
    QStringList libraryPaths() const;
    static bool isNetworkPath(const QString &path);
    bool saveLibraryPaths(const QStringList &arg);

    int currentLibraryPath() const;
    bool saveCurrentLibraryPath(int arg);
    QStringList libraryExpandedPaths() const;
    bool saveLibraryExpandedPaths(const QStringList &arg);

    int libraryViewScrollPosition() const;
    bool saveLibraryViewScrollPosition(int val);

    int playlistViewScrollPosition() const;
    bool savePlaylistViewScrollPosition(int val);

    int volume() const;

    int totalPlaybackTime() const;
    bool saveTotalPlaybackTime(int arg);

    QByteArray outputDeviceId() const;
    bool saveOutputDeviceId(const QByteArray &arg);

    QList<Eq::EqProfile> eqProfiles() const;
    bool saveEqProfiles(const QList<Eq::EqProfile> &arg);

    Eq::DeviceSettings eqDeviceSettings(const QByteArray &device_id) const;
    bool saveEqDeviceSettings(const QByteArray &device_id, const Eq::DeviceSettings &arg);
    bool dropEqProfileFromDevices(const QString &profile_name);

    QString colorScheme() const;
    void saveColorScheme(const QString &arg);

    QString resumeTrackPath() const;
    void saveResumeTrackPath(const QString &arg);

    int resumeTrackSeconds() const;
    void saveResumeTrackSeconds(int arg);

  private:
    Config::Storage storage;

    Config::Value serializeTrack(const Track &t) const;
    Track deserializeTrack(const Config::Value &v) const;

  };
}

#endif // LOCAL_H
