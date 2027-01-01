#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include "config/global.h"
#include "config/local.h"
#include "shortcuts.h"
#include "shortcuts_ui/shortcutseditor.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>

#include <functional>

class SettingsDialog : public QDialog {
  Q_OBJECT
public:
  explicit SettingsDialog(Config::Global &global_c, Config::Local &local_c, Shortcuts *shortcuts, QWidget *parent = nullptr);

signals:
  void trayIconToggled();
  void colorSchemeChanged(const QString &scheme);
  void crossfadeChanged();
  void replayGainChanged();
  void libraryFoldersChanged();

private:
  Config::Global &global_conf;
  Config::Local &local_conf;

  QCheckBox *check_inhibit_sleep = nullptr;
#ifdef ENABLE_GAPLESS
  QSpinBox *spin_crossfade = nullptr;
  QCheckBox *check_crossfade_skip_album = nullptr;
  QCheckBox *check_mixramp = nullptr;
  QSpinBox *spin_mixramp_db = nullptr;
  QComboBox *combo_rg_mode = nullptr;
  QDoubleSpinBox *spin_rg_preamp = nullptr;
  QSpinBox *spin_rg_dynamics = nullptr;
  QDoubleSpinBox *spin_rg_fallback = nullptr;
  QCheckBox *check_rg_clip = nullptr;
#endif
  QSpinBox *spin_buffer_kib = nullptr;

  QListWidget *list_folders = nullptr;
  QCheckBox *check_tray_icon = nullptr;
  QCheckBox *check_minimize_to_tray = nullptr;
  QCheckBox *check_auto_update = nullptr;
  QCheckBox *check_show_headers = nullptr;
  QComboBox *combo_color_scheme = nullptr;

  QComboBox *combo_library_filter_scope = nullptr;
  QCheckBox *check_library_delete_permanently = nullptr;

  QTableWidget *table_columns = nullptr;
  QListWidget *list_covers = nullptr;

#if defined(ENABLE_QHOTKEY)
  QCheckBox *check_global_hotkeys = nullptr;
#endif
  QSpinBox *spin_playback_log_size = nullptr;
#ifdef ENABLE_GAPLESS
  QSpinBox *spin_gapless_cache_mb = nullptr;
#endif

  QListWidget *list_mpris_blacklist = nullptr;

  ShortcutsEditor *shortcuts_editor = nullptr;

  QDialogButtonBox *button_box = nullptr;

  bool tray_was_enabled = false;

  QWidget *buildGeneralTab();
  QWidget *buildPlaybackTab();
  QWidget *buildLibraryTab();
  QWidget *buildPlaylistTab();
  QWidget *buildAdvancedTab();
  QLayout *buildCacheButtons(const QString &open_text, const QString &clear_text,
                             const QString &confirm_text,
                             std::function<QString()> dir, std::function<int()> clear);

  void populateColumns();
  void populateCovers();
  void populateProviders(QListWidget *list, const QStringList &known,
                         const QStringList &configured,
                         QString (*display_name)(const QString &));
  void populateMprisBlacklist();

  void fitColumnsTableHeight();

  PlaylistUi::ColumnsConfig collectColumns() const;
  QStringList collectProviders(const QListWidget *list) const;
  QStringList collectMprisBlacklist() const;

  void apply();
  void onButtonBoxClicked(QAbstractButton *btn);
};

#endif // SETTINGSDIALOG_H
