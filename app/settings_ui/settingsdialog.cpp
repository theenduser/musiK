#include "settings_ui/settingsdialog.h"
#include "playlist_ui/columnsconfig.h"
#include "config/storage.h"
#include "coverart/online/cache.h"
#include "coverart/online/providerchain.h"
#include "move_to_trash.h"
#ifdef ENABLE_GAPLESS
  #include "playback/gapless/crossfade.h"
#endif
#ifdef ENABLE_CRASH_HANDLER
  #include "crash_handler.h"
#endif

#include <algorithm>

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPalette>
#include <QPair>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QTabWidget>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace {
  constexpr int BUFFER_BYTES_PER_KIB = 1024;
}

namespace {
  constexpr int kIndent = 20; // a dependent option sits this far in under the one it depends on

  // A note: italic, in the normal text color so it stays readable.
  QLabel *hintLabel(const QString &text) {
    auto *label = new QLabel(text);
    label->setWordWrap(true);
    QFont font = label->font();
    font.setItalic(true);
    label->setFont(font);
    return label;
  }

  // Labels on the left, fields at their natural size, so the rows of a group line up.
  QFormLayout *newForm() {
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setLabelAlignment(Qt::AlignLeft);
    return form;
  }

  // A tab page that scrolls when it is too tall, instead of stretching the dialog.
  QScrollArea *scrollable(QWidget *page) {
    auto *area = new QScrollArea;
    area->setWidget(page);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    return area;
  }

  // A table cell that shows plain text and turns into a drop-down only while it is edited.
  // The model holds the key ("track_number"); the delegate shows the label ("Track number").
  class ChoiceDelegate : public QStyledItemDelegate {
  public:
    using Choices = QList<QPair<QString, QString>>; // key, label

    ChoiceDelegate(const Choices &choices, QObject *parent) : QStyledItemDelegate(parent), choices(choices) {}

    QString displayText(const QVariant &value, const QLocale &) const override {
      for (const auto &choice : choices) {
        if (choice.first == value.toString()) {
          return choice.second;
        }
      }
      return value.toString();
    }

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const override {
      auto *combo = new QComboBox(parent);
      for (const auto &choice : choices) {
        combo->addItem(choice.second, choice.first);
      }
      auto *self = const_cast<ChoiceDelegate *>(this);
      QObject::connect(combo, QOverload<int>::of(&QComboBox::activated), self, [self, combo]() {
        emit self->commitData(combo);
        emit self->closeEditor(combo);
      });
      QTimer::singleShot(0, combo, &QComboBox::showPopup);
      return combo;
    }

    void setEditorData(QWidget *editor, const QModelIndex &index) const override {
      auto *combo = static_cast<QComboBox *>(editor);
      const QString key = index.data(Qt::EditRole).toString();
      int at = combo->findData(key);
      if (at < 0) {
        combo->addItem(key, key);
        at = combo->count() - 1;
      }
      combo->setCurrentIndex(at);
    }

    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override {
      model->setData(index, static_cast<QComboBox *>(editor)->currentData(), Qt::EditRole);
    }

    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &) const override {
      editor->setGeometry(option.rect);
    }

  private:
    Choices choices;
  };
}

SettingsDialog::SettingsDialog(Config::Global &global_c, Config::Local &local_c, Shortcuts *shortcuts, QWidget *parent) :
  QDialog(parent), global_conf(global_c), local_conf(local_c)
{
  setWindowTitle(tr("Settings"));
  resize(640, 520);

  shortcuts_editor = new ShortcutsEditor(shortcuts);

  auto *tabs = new QTabWidget(this);
  tabs->addTab(scrollable(buildGeneralTab()),  tr("General"));
  tabs->addTab(scrollable(buildLibraryTab()),  tr("Library"));
  tabs->addTab(scrollable(buildPlaylistTab()), tr("Playlist"));
  tabs->addTab(scrollable(buildPlaybackTab()), tr("Playback"));
  tabs->addTab(shortcuts_editor,               tr("Keyboard shortcuts"));
  tabs->addTab(scrollable(buildAdvancedTab()), tr("Advanced"));

  button_box = new QDialogButtonBox(
    QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel,
    this);

  auto *root = new QVBoxLayout(this);
  root->addWidget(tabs);
  root->addWidget(button_box);

  populateColumns();
  populateCovers();
  populateMprisBlacklist();
  fitColumnsTableHeight();

  if (check_minimize_to_tray) {
    check_minimize_to_tray->setEnabled(check_tray_icon->isChecked());
    connect(check_tray_icon, &QCheckBox::toggled,
            check_minimize_to_tray, &QCheckBox::setEnabled);
  }

  tray_was_enabled = check_tray_icon->isChecked();

  connect(button_box, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
  connect(button_box, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
  connect(button_box, &QDialogButtonBox::clicked,
          this, &SettingsDialog::onButtonBoxClicked);
}

QWidget *SettingsDialog::buildGeneralTab() {
  auto *page = new QWidget;
  auto *vbox = new QVBoxLayout(page);

  // Appearance
  auto *gb_look = new QGroupBox(tr("Appearance"));
  auto *look = newForm();
  gb_look->setLayout(look);

  combo_color_scheme = new QComboBox;
  combo_color_scheme->addItem(tr("Follow system"), "auto");
  combo_color_scheme->addItem(tr("Light"), "light");
  combo_color_scheme->addItem(tr("Dark"), "dark");
  combo_color_scheme->setCurrentIndex(std::max(0, combo_color_scheme->findData(local_conf.colorScheme())));
  look->addRow(tr("Theme:"), combo_color_scheme);
  vbox->addWidget(gb_look);

  // System
  auto *gb_system = new QGroupBox(tr("System"));
  auto *sv = new QVBoxLayout(gb_system);

  check_tray_icon = new QCheckBox(tr("Show system tray icon"));
  check_tray_icon->setChecked(global_conf.trayIconEnabled());
  sv->addWidget(check_tray_icon);

  if (!QSystemTrayIcon::isSystemTrayAvailable()) {
    sv->addWidget(hintLabel(
      tr("No system tray detected. On GNOME, install the "
         "\"AppIndicator and KStatusNotifierItem Support\" extension "
         "for the tray icon to appear.")));
  }

  check_minimize_to_tray = new QCheckBox(tr("Close to tray instead of quitting"));
  check_minimize_to_tray->setChecked(global_conf.minimizeToTray());
  auto *tray_child = new QHBoxLayout;
  tray_child->addSpacing(kIndent);
  tray_child->addWidget(check_minimize_to_tray);
  tray_child->addStretch();
  sv->addLayout(tray_child);

#if defined(ENABLE_UPDATE_CHECK)
  check_auto_update = new QCheckBox(tr("Check for updates on startup"));
  check_auto_update->setChecked(!global_conf.disableAutoUpdateCheck());
  sv->addWidget(check_auto_update);
#endif

  check_inhibit_sleep = new QCheckBox(tr("Prevent system sleep while playing"));
  check_inhibit_sleep->setChecked(global_conf.inhibitSleepWhilePlaying());
  sv->addWidget(check_inhibit_sleep);
  vbox->addWidget(gb_system);

  vbox->addStretch();
  return page;
}

QWidget *SettingsDialog::buildLibraryTab() {
  auto *page = new QWidget;
  auto *vbox = new QVBoxLayout(page);

  // Music folders
  auto *gb_folders = new QGroupBox(tr("Music folders"));
  auto *fv = new QVBoxLayout(gb_folders);

  list_folders = new QListWidget;
  list_folders->setDragDropMode(QAbstractItemView::InternalMove);
  list_folders->setMaximumHeight(90);
  for (const QString &path : local_conf.libraryPaths()) {
    list_folders->addItem(path);
  }
  auto *add_folder = new QPushButton(tr("Add folder…"));
  connect(add_folder, &QPushButton::clicked, this, [this]() {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Select music folder"));
    if (dir.isEmpty()) {
      return;
    }
    if (Config::Local::isNetworkPath(dir)) {
      QMessageBox::information(this, tr("Select music folder"), tr("Folders on a network share are not supported."));
      return;
    }
    list_folders->addItem(dir);
  });
  auto *remove_folder = new QPushButton(tr("Remove"));
  connect(remove_folder, &QPushButton::clicked, this, [this]() {
    qDeleteAll(list_folders->selectedItems());
  });
  auto *folder_buttons = new QVBoxLayout;
  folder_buttons->addWidget(add_folder);
  folder_buttons->addWidget(remove_folder);
  folder_buttons->addStretch();
  auto *folders_row = new QHBoxLayout;
  folders_row->addWidget(list_folders, 1);
  folders_row->addLayout(folder_buttons);
  fv->addWidget(hintLabel(tr("Each folder gets a tab; drag to reorder. Network shares are not supported.")));
  fv->addLayout(folders_row);
  vbox->addWidget(gb_folders);

  // Options
  auto *gb_options = new QGroupBox(tr("Options"));
  auto *options = newForm();
  gb_options->setLayout(options);

  combo_library_filter_scope = new QComboBox;
  combo_library_filter_scope->addItem(tr("All levels (default)"), "all_levels");
  combo_library_filter_scope->addItem(tr("Top level only"),       "top_level_only");
  {
    const QString current = global_conf.libraryFilterScope();
    int idx = 0; // fall back to "all_levels" on empty/unknown
    for (int i = 0; i < combo_library_filter_scope->count(); ++i) {
      if (combo_library_filter_scope->itemData(i).toString() == current) {
        idx = i;
        break;
      }
    }
    combo_library_filter_scope->setCurrentIndex(idx);
  }
  options->addRow(tr("Filter scope:"), combo_library_filter_scope);

  check_radio = new QCheckBox(tr("Internet radio (adds a stations tab to the library)"));
  check_radio->setChecked(local_conf.radioEnabled());
  options->addRow(check_radio);

  if (trashSupported()) {
    check_library_delete_permanently = new QCheckBox(tr("Delete files permanently instead of moving to trash"));
    check_library_delete_permanently->setChecked(global_conf.libraryDeletePermanently());
    options->addRow(check_library_delete_permanently);
  }
  vbox->addWidget(gb_options);

  // Album covers
  auto *gb_covers = new QGroupBox(tr("Album covers"));
  auto *cv = new QVBoxLayout(gb_covers);
  cv->addWidget(hintLabel(
    tr("Embedded tags and files next to the music are always used first. "
       "These online sources are tried when nothing is found locally.")));
  auto *covers_label = new QLabel(tr("Download missing covers from (drag to reorder, uncheck to disable):"));
  covers_label->setWordWrap(true);
  cv->addWidget(covers_label);
  list_covers = new QListWidget;
  list_covers->setDragDropMode(QAbstractItemView::InternalMove);
  list_covers->setSelectionMode(QAbstractItemView::SingleSelection);
  list_covers->setMaximumHeight(100);
  cv->addWidget(list_covers);
  cv->addLayout(buildCacheButtons(tr("Open covers folder"), tr("Clear downloaded covers"),
                                  tr("Delete all covers downloaded from online providers?"),
                                  []() { return CoverArt::Online::Cache::instance().dir(); },
                                  []() { return CoverArt::Online::Cache::instance().clear(); }));
  vbox->addWidget(gb_covers);

  vbox->addStretch();
  return page;
}

QWidget *SettingsDialog::buildPlaylistTab() {
  auto *page = new QWidget;
  auto *cv = new QVBoxLayout(page);

  const ChoiceDelegate::Choices fields = {
    { "artist", tr("Artist") }, { "album_artist", tr("Album artist") }, { "album", tr("Album") },
    { "title", tr("Title") }, { "year", tr("Year") }, { "length", tr("Length") },
    { "track_number", tr("Track number") }, { "disc_number", tr("Disc number") },
    { "path", tr("Path") }, { "url", tr("URL") }, { "filename", tr("File name") },
    { "format", tr("Format") }, { "bitrate", tr("Bitrate") }, { "channels", tr("Channels") },
    { "sample_rate", tr("Sample rate") },
  };
  const ChoiceDelegate::Choices alignments = {
    { "left", tr("Left") }, { "center", tr("Center") }, { "right", tr("Right") },
  };

  table_columns = new QTableWidget;
  table_columns->setColumnCount(2);
  table_columns->setHorizontalHeaderLabels({tr("Field"), tr("Alignment")});
  table_columns->setItemDelegateForColumn(0, new ChoiceDelegate(fields, table_columns));
  table_columns->setItemDelegateForColumn(1, new ChoiceDelegate(alignments, table_columns));
  table_columns->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::SelectedClicked |
                                 QAbstractItemView::EditKeyPressed);
  table_columns->verticalHeader()->setVisible(false);
  table_columns->setShowGrid(false);
  table_columns->setAlternatingRowColors(true);
  auto *cols_header = table_columns->horizontalHeader();
  cols_header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  cols_header->setHighlightSections(false);
  cols_header->setSectionResizeMode(0, QHeaderView::Stretch);          // Field — take slack
  cols_header->setSectionResizeMode(1, QHeaderView::ResizeToContents); // Alignment
  table_columns->setSelectionBehavior(QAbstractItemView::SelectRows);
  table_columns->setSelectionMode(QAbstractItemView::SingleSelection);
  table_columns->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  table_columns->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  cv->addWidget(table_columns);

  auto *col_btns = new QHBoxLayout;
  auto *btn_add = new QPushButton(tr("Add"));
  auto *btn_rem = new QPushButton(tr("Remove"));
  auto *btn_up  = new QPushButton(tr("Move up"));
  auto *btn_dn  = new QPushButton(tr("Move down"));
  auto *btn_reset_cols = new QPushButton(tr("Restore defaults"));
  col_btns->addWidget(btn_add);
  col_btns->addWidget(btn_rem);
  col_btns->addWidget(btn_up);
  col_btns->addWidget(btn_dn);
  col_btns->addStretch();
  col_btns->addWidget(btn_reset_cols);
  cv->addLayout(col_btns);
  cv->addWidget(hintLabel(tr("Click a field or alignment to change it. Changes to the columns take effect after a restart.")));

  auto add_column_row = [this](const QString &field, const QString &align) {
    const int r = table_columns->rowCount();
    table_columns->insertRow(r);
    table_columns->setItem(r, 0, new QTableWidgetItem(field));
    table_columns->setItem(r, 1, new QTableWidgetItem(align));
  };

  connect(btn_add, &QPushButton::clicked, this, [this, add_column_row]() {
    add_column_row("artist", "left");
    fitColumnsTableHeight();
  });
  connect(btn_rem, &QPushButton::clicked, this, [this]() {
    int r = table_columns->currentRow();
    if (r >= 0) {
      table_columns->removeRow(r);
      fitColumnsTableHeight();
    }
  });
  auto move_row = [this](int delta) {
    const int r = table_columns->currentRow();
    const int nr = r + delta;
    if (r < 0 || nr < 0 || nr >= table_columns->rowCount()) return;
    for (int column = 0; column < 2; ++column) {
      auto *a = table_columns->item(r, column);
      auto *b = table_columns->item(nr, column);
      const QString text = a->text();
      a->setText(b->text());
      b->setText(text);
    }
    table_columns->setCurrentCell(nr, 0);
  };
  connect(btn_up, &QPushButton::clicked, this, [move_row]() { move_row(-1); });
  connect(btn_dn, &QPushButton::clicked, this, [move_row]() { move_row(+1); });
  connect(btn_reset_cols, &QPushButton::clicked, this, [this, add_column_row]() {
    table_columns->setRowCount(0);
    PlaylistUi::ColumnsConfig defaults;
    for (int i = 1; i <= defaults.count(); ++i) {
      add_column_row(defaults.field(i), PlaylistUi::ColumnsConfig::alignName(defaults.align(i)));
    }
    fitColumnsTableHeight();
  });

  cv->addStretch();
  return page;
}

QWidget *SettingsDialog::buildPlaybackTab() {
  auto *page = new QWidget;
  auto *pv = new QVBoxLayout(page);

#ifdef ENABLE_GAPLESS
  namespace Crossfade = Playback::Gapless::Crossfade;
  auto *gb_crossfade = new QGroupBox(tr("Crossfade"));
  auto *xform = newForm();
  gb_crossfade->setLayout(xform);

  spin_crossfade = new QSpinBox;
  spin_crossfade->setRange(0, Crossfade::kMaxSeconds);
  spin_crossfade->setSuffix(" " + tr("s"));
  spin_crossfade->setSpecialValueText(tr("Off"));
  spin_crossfade->setValue(std::clamp(global_conf.crossfadeSeconds(), 0, Crossfade::kMaxSeconds));
  xform->addRow(tr("Duration:"), spin_crossfade);

  check_crossfade_skip_album = new QCheckBox(tr("Skip crossfade within albums"));
  check_crossfade_skip_album->setChecked(global_conf.crossfadeSkipAlbum());
  xform->addRow(check_crossfade_skip_album);

  check_mixramp = new QCheckBox(tr("MixRamp (overlap by loudness)"));
  check_mixramp->setChecked(global_conf.mixRamp());
  xform->addRow(check_mixramp);

  auto *mixramp_label = new QLabel(tr("MixRamp level:"));
  mixramp_label->setIndent(kIndent);
  spin_mixramp_db = new QSpinBox;
  spin_mixramp_db->setRange(Crossfade::kMixRampMinDb, Crossfade::kMixRampMaxDb);
  spin_mixramp_db->setSuffix(" " + tr("dB"));
  spin_mixramp_db->setValue(std::clamp(global_conf.mixRampDb().value_or(Crossfade::kMixRampDefaultDb),
                                       Crossfade::kMixRampMinDb, Crossfade::kMixRampMaxDb));
  spin_mixramp_db->setToolTip(tr("Loudness where the two songs meet, relative to the ReplayGain reference. "
                                 "A higher level gives a longer overlap."));
  xform->addRow(mixramp_label, spin_mixramp_db);
  pv->addWidget(gb_crossfade);

  auto sync_crossfade_rows = [this, mixramp_label]() {
    const bool on = spin_crossfade->value() > 0;
    check_crossfade_skip_album->setEnabled(on);
    check_mixramp->setEnabled(on);
    const bool level = on && check_mixramp->isChecked();
    mixramp_label->setEnabled(level);
    spin_mixramp_db->setEnabled(level);
  };
  connect(spin_crossfade, qOverload<int>(&QSpinBox::valueChanged), this, sync_crossfade_rows);
  connect(check_mixramp, &QCheckBox::toggled, this, sync_crossfade_rows);
  sync_crossfade_rows();

  auto *gb_rg = new QGroupBox(tr("ReplayGain"));
  auto *rform = newForm();
  gb_rg->setLayout(rform);

  combo_rg_mode = new QComboBox;
  combo_rg_mode->addItem(tr("Off"), QStringLiteral("off"));
  combo_rg_mode->addItem(tr("Track gain"), QStringLiteral("track"));
  combo_rg_mode->addItem(tr("Album gain"), QStringLiteral("album"));
  combo_rg_mode->setCurrentIndex(std::max(0, combo_rg_mode->findData(global_conf.replayGainMode())));
  rform->addRow(tr("Mode:"), combo_rg_mode);

  spin_rg_preamp = new QDoubleSpinBox;
  spin_rg_preamp->setRange(-15.0, 15.0);
  spin_rg_preamp->setSingleStep(0.5);
  spin_rg_preamp->setDecimals(1);
  spin_rg_preamp->setSuffix(" " + tr("dB"));
  spin_rg_preamp->setValue(global_conf.replayGainPreampDb());
  rform->addRow(tr("Preamp:"), spin_rg_preamp);

  spin_rg_dynamics = new QSpinBox;
  spin_rg_dynamics->setRange(0, 100);
  spin_rg_dynamics->setSingleStep(10);
  spin_rg_dynamics->setSuffix(" %");
  spin_rg_dynamics->setValue(std::clamp(global_conf.replayGainDynamicsPct(), 0, 100));
  spin_rg_dynamics->setToolTip(
      tr("ReplayGain measures dense, heavily compressed music as louder than it sounds, so metal "
         "and pop end up too quiet next to classical or jazz. This nudges them back. 0 % turns it "
         "off. Needs a peak value in the tags."));
  rform->addRow(tr("Dynamics compensation:"), spin_rg_dynamics);

  spin_rg_fallback = new QDoubleSpinBox;
  spin_rg_fallback->setRange(-15.0, 15.0);
  spin_rg_fallback->setSingleStep(0.5);
  spin_rg_fallback->setDecimals(1);
  spin_rg_fallback->setSuffix(" " + tr("dB"));
  spin_rg_fallback->setValue(global_conf.replayGainFallbackDb());
  rform->addRow(tr("Untagged tracks:"), spin_rg_fallback);

  check_rg_clip = new QCheckBox(tr("Prevent clipping (use the peak in the tags)"));
  check_rg_clip->setChecked(!global_conf.replayGainAllowClipping());
  rform->addRow(check_rg_clip);

  rform->addRow(hintLabel(tr("The gain is read from the ReplayGain tags in your files. Tracks without tags and radio streams use the untagged level.")));
  pv->addWidget(gb_rg);
#endif

  auto *gb_buffer = new QGroupBox(tr("Buffering"));
  auto *bform = newForm();
  gb_buffer->setLayout(bform);

  spin_buffer_kib = new QSpinBox;
  spin_buffer_kib->setRange(16, 4096);
  spin_buffer_kib->setSuffix(" " + tr("KiB"));
  int bytes = global_conf.streamBufferSize();
  if (bytes <= 0) bytes = 128 * BUFFER_BYTES_PER_KIB;
  spin_buffer_kib->setValue(bytes / BUFFER_BYTES_PER_KIB);
  bform->addRow(tr("Stream buffer size:"), spin_buffer_kib);
  bform->addRow(hintLabel(tr("Increase this if your radio stream is stuttering.")));

#ifdef ENABLE_GAPLESS
  spin_gapless_cache_mb = new QSpinBox;
  spin_gapless_cache_mb->setRange(1, 8192);
  spin_gapless_cache_mb->setSuffix(" " + tr("MB"));
  int gcache_mb = global_conf.gaplessCacheSizeMb();
  spin_gapless_cache_mb->setValue(gcache_mb > 0 ? gcache_mb : 100);
  bform->addRow(tr("Gapless memory buffer:"), spin_gapless_cache_mb);
  bform->addRow(hintLabel(tr(
    "Decoded audio kept in memory so track transitions are gapless and seeking "
    "within a track is instant. A larger buffer caches more (or longer) tracks; "
    "100 MB suits most libraries. Takes effect after a restart.")));
#endif
  pv->addWidget(gb_buffer);

  pv->addStretch();
  return page;
}

QLayout *SettingsDialog::buildCacheButtons(const QString &open_text, const QString &clear_text,
                                           const QString &confirm_text,
                                           std::function<QString()> dir,
                                           std::function<int()> clear) {
  auto *row = new QHBoxLayout;
  auto *open_btn = new QPushButton(open_text);
  auto *clear_btn = new QPushButton(clear_text);
  row->addWidget(open_btn);
  row->addWidget(clear_btn);
  row->addStretch();

  connect(open_btn, &QPushButton::clicked, this, [dir]() {
    // The cache constructor creates the directory, so this works before the first download too.
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir()));
  });
  connect(clear_btn, &QPushButton::clicked, this, [this, clear, clear_text, confirm_text]() {
    if (QMessageBox::question(this, clear_text, confirm_text) != QMessageBox::Yes) {
      return;
    }
    QMessageBox::information(this, clear_text, tr("Removed %n file(s).", nullptr, clear()));
  });
  return row;
}

QWidget *SettingsDialog::buildAdvancedTab() {
  auto *page = new QWidget;
  auto *vbox = new QVBoxLayout(page);

#if defined(ENABLE_QHOTKEY)
  // Global media keys. Wayland does not allow grabbing them, so there is nothing to show there;
  // the desktop's own keyboard settings reach musiK over MPRIS.
  if (QGuiApplication::platformName() != "wayland") {
    auto *gb_keys = new QGroupBox(tr("Media keys"));
    auto *kv = new QVBoxLayout(gb_keys);
    check_global_hotkeys = new QCheckBox(tr("Grab global media keys"));
    check_global_hotkeys->setChecked(!local_conf.disableQhotkey());
    kv->addWidget(check_global_hotkeys);
    kv->addWidget(hintLabel(tr("Takes effect after a restart.")));
    vbox->addWidget(gb_keys);
  }
#endif

  // Playback log
  auto *gb_log = new QGroupBox(tr("Playback log"));
  auto *lform = newForm();
  gb_log->setLayout(lform);
  spin_playback_log_size = new QSpinBox;
  spin_playback_log_size->setRange(10, 10000);
  spin_playback_log_size->setSuffix(" " + tr("entries"));
  int plog_default = global_conf.playbackLogSize();
  spin_playback_log_size->setValue(plog_default > 0 ? plog_default : 100);
  lform->addRow(tr("Keep the last:"), spin_playback_log_size);
  vbox->addWidget(gb_log);

#ifdef MPRIS_ENABLE
  auto *gb_mpris = new QGroupBox(tr("MPRIS blacklist"));
  auto *mv = new QVBoxLayout(gb_mpris);
  mv->addWidget(hintLabel(tr(
    "Media keys and other programs control musiK over MPRIS. Commands from a program "
    "whose command line contains one of these names are ignored, for example when a "
    "background service keeps pausing or skipping tracks (try \"wireplumber\").")));
  list_mpris_blacklist = new QListWidget;
  list_mpris_blacklist->setMaximumHeight(100);
  mv->addWidget(list_mpris_blacklist);
  auto *mpris_btns = new QHBoxLayout;
  auto *mp_add = new QPushButton(tr("Add"));
  auto *mp_rem = new QPushButton(tr("Remove"));
  mpris_btns->addWidget(mp_add);
  mpris_btns->addWidget(mp_rem);
  mpris_btns->addStretch();
  mv->addLayout(mpris_btns);
  vbox->addWidget(gb_mpris);

  connect(mp_add, &QPushButton::clicked, this, [this]() {
    bool ok = false;
    QString name = QInputDialog::getText(this, tr("Add MPRIS sender"),
      tr("Sender name:"), QLineEdit::Normal, QString(), &ok);
    if (ok && !name.trimmed().isEmpty()) {
      list_mpris_blacklist->addItem(name.trimmed());
    }
  });
  connect(mp_rem, &QPushButton::clicked, this, [this]() {
    qDeleteAll(list_mpris_blacklist->selectedItems());
  });
#endif

  // Files
  auto *gb_files = new QGroupBox(tr("Files"));
  auto *files = new QHBoxLayout(gb_files);
  auto *open_config_dir_btn = new QPushButton(tr("Open config directory"));
  connect(open_config_dir_btn, &QPushButton::clicked, this, []() {
    QDesktopServices::openUrl(QUrl::fromLocalFile(Config::Storage::configPath()));
  });
  files->addWidget(open_config_dir_btn);
#ifdef ENABLE_CRASH_HANDLER
  auto *open_crash_log_dir_btn = new QPushButton(tr("Open crash log directory"));
  connect(open_crash_log_dir_btn, &QPushButton::clicked, this, []() {
    const QString dir = QFileInfo(QString::fromStdString(musik::crash_log_path())).absolutePath();
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
  });
  files->addWidget(open_crash_log_dir_btn);
#endif
  files->addStretch();
  vbox->addWidget(gb_files);

  vbox->addStretch();
  return page;
}

void SettingsDialog::populateColumns() {
  auto cfg = global_conf.columnsConfig();
  // ColumnsConfig::field/align use 1-based indexing.
  for (int i = 1; i <= cfg.count(); ++i) {
    const int r = table_columns->rowCount();
    table_columns->insertRow(r);
    table_columns->setItem(r, 0, new QTableWidgetItem(cfg.field(i)));
    table_columns->setItem(r, 1, new QTableWidgetItem(QString(PlaylistUi::ColumnsConfig::alignName(cfg.align(i)))));
  }
}

void SettingsDialog::populateCovers() {
  populateProviders(list_covers, CoverArt::Online::ProviderChain::knownProviders(),
                    global_conf.coverProviders(), &CoverArt::Online::ProviderChain::displayName);
}

void SettingsDialog::populateProviders(QListWidget *list, const QStringList &known,
                                       const QStringList &configured,
                                       QString (*display_name)(const QString &)) {
  // Configured ones first (in order), then any known-but-disabled providers as unchecked. Names the chain
  // doesn't know are dropped, which is how legacy built-in entries retire themselves on the next save.
  QStringList all;
  for (const auto &p : configured) {
    if (known.contains(p) && !all.contains(p)) all << p;
  }
  for (const auto &p : known) {
    if (!all.contains(p)) all << p;
  }
  for (const auto &p : all) {
    auto *item = new QListWidgetItem(display_name(p));
    item->setData(Qt::UserRole, p);
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsUserCheckable |
                   Qt::ItemIsEnabled | Qt::ItemIsDragEnabled);
    item->setCheckState(configured.contains(p) ? Qt::Checked : Qt::Unchecked);
    list->addItem(item);
  }
}

void SettingsDialog::fitColumnsTableHeight() {
  table_columns->resizeRowsToContents();
  int h = table_columns->horizontalHeader()->sizeHint().height();
  for (int r = 0; r < table_columns->rowCount(); ++r) {
    h += table_columns->rowHeight(r);
  }
  h += 2 * table_columns->frameWidth();
  table_columns->setFixedHeight(h + 2);
}

void SettingsDialog::populateMprisBlacklist() {
  if (!list_mpris_blacklist) return;
  for (const auto &name : global_conf.mprisBlacklist()) {
    list_mpris_blacklist->addItem(name);
  }
}

PlaylistUi::ColumnsConfig SettingsDialog::collectColumns() const {
  QVector<QString> fields;
  QVector<Qt::Alignment> aligns;

  for (int r = 0; r < table_columns->rowCount(); ++r) {
    auto *f = table_columns->item(r, 0);
    auto *a = table_columns->item(r, 1);

    fields << (f ? f->text() : QString("title"));
    aligns << PlaylistUi::ColumnsConfig::alignFromName(a ? a->text() : QString());
  }

  PlaylistUi::ColumnsConfig result;
  result.setFields(fields);
  result.setAligns(aligns);
  result.vaidate();
  return result;
}

QStringList SettingsDialog::collectProviders(const QListWidget *list) const {
  QStringList result;
  if (!list) return result;
  // Row order is the fallback order; unchecked means absent.
  for (int i = 0; i < list->count(); ++i) {
    auto *item = list->item(i);
    if (item->checkState() == Qt::Checked) {
      result << item->data(Qt::UserRole).toString();
    }
  }
  return result;
}

QStringList SettingsDialog::collectMprisBlacklist() const {
  QStringList result;
  if (!list_mpris_blacklist) return result;
  for (int i = 0; i < list_mpris_blacklist->count(); ++i) {
    result << list_mpris_blacklist->item(i)->text();
  }
  return result;
}

void SettingsDialog::apply() {
  // Playback
  global_conf.saveInhibitSleepWhilePlaying(check_inhibit_sleep->isChecked());
#ifdef ENABLE_GAPLESS
  const bool crossfade_changed =
      global_conf.crossfadeSeconds() != spin_crossfade->value() ||
      global_conf.crossfadeSkipAlbum() != check_crossfade_skip_album->isChecked() ||
      global_conf.mixRamp() != check_mixramp->isChecked() ||
      global_conf.mixRampDb().value_or(Playback::Gapless::Crossfade::kMixRampDefaultDb) != spin_mixramp_db->value();
  global_conf.saveCrossfadeSeconds(spin_crossfade->value());
  global_conf.saveCrossfadeSkipAlbum(check_crossfade_skip_album->isChecked());
  global_conf.saveMixRamp(check_mixramp->isChecked());
  global_conf.saveMixRampDb(spin_mixramp_db->value());
  if (crossfade_changed) {
    emit crossfadeChanged();
  }

  const bool replay_gain_changed =
      global_conf.replayGainMode() != combo_rg_mode->currentData().toString() ||
      global_conf.replayGainPreampDb() != spin_rg_preamp->value() ||
      global_conf.replayGainDynamicsPct() != spin_rg_dynamics->value() ||
      global_conf.replayGainFallbackDb() != spin_rg_fallback->value() ||
      global_conf.replayGainAllowClipping() == check_rg_clip->isChecked();
  global_conf.saveReplayGainMode(combo_rg_mode->currentData().toString());
  global_conf.saveReplayGainPreampDb(spin_rg_preamp->value());
  global_conf.saveReplayGainDynamicsPct(spin_rg_dynamics->value());
  global_conf.saveReplayGainFallbackDb(spin_rg_fallback->value());
  global_conf.saveReplayGainAllowClipping(!check_rg_clip->isChecked());
  if (replay_gain_changed) {
    emit replayGainChanged();
  }
#endif

  // Interface
  global_conf.saveTrayIconEnabled(check_tray_icon->isChecked());
  if (check_minimize_to_tray) {
    global_conf.saveMinimizeToTray(check_minimize_to_tray->isChecked());
  }
  if (check_auto_update) {
    global_conf.saveDisableAutoUpdateCheck(!check_auto_update->isChecked());
  }
  const QString color_scheme = combo_color_scheme->currentData().toString();
  const bool color_scheme_changed = color_scheme != local_conf.colorScheme();
  local_conf.saveColorScheme(color_scheme);

  // Library
  global_conf.saveLibraryFilterScope(combo_library_filter_scope->currentData().toString());
  if (check_library_delete_permanently) {
    global_conf.saveLibraryDeletePermanently(check_library_delete_permanently->isChecked());
  }

  // Columns
  global_conf.saveColumnsConfig(collectColumns());

  // Online covers
  global_conf.saveCoverProviders(collectProviders(list_covers));

  // Advanced
#if defined(ENABLE_QHOTKEY)
  // Disabled on wayland, where the checkbox reflects the platform, not the stored value.
  if (check_global_hotkeys && check_global_hotkeys->isEnabled()) {
    local_conf.saveDisableQhotkey(!check_global_hotkeys->isChecked());
  }
#endif
  global_conf.saveStreamBufferSize(spin_buffer_kib->value() * BUFFER_BYTES_PER_KIB);
  global_conf.savePlaybackLogSize(spin_playback_log_size->value());
#ifdef ENABLE_GAPLESS
  if (spin_gapless_cache_mb) {
    global_conf.saveGaplessCacheSizeMb(spin_gapless_cache_mb->value());
  }
#endif
#ifdef MPRIS_ENABLE
  if (list_mpris_blacklist) {
    global_conf.saveMprisBlacklist(collectMprisBlacklist());
  }
#endif

  shortcuts_editor->apply();

  QStringList folders;
  for (int i = 0; i < list_folders->count(); ++i) {
    folders << list_folders->item(i)->text();
  }
  const bool radio_changed = check_radio->isChecked() != local_conf.radioEnabled();
  local_conf.saveRadioEnabled(check_radio->isChecked());
  const bool folders_changed = radio_changed || folders != local_conf.libraryPaths();
  if (folders != local_conf.libraryPaths()) {
    local_conf.saveLibraryPaths(folders);
  }

  global_conf.sync();
  local_conf.sync();

  if (folders_changed) {
    emit libraryFoldersChanged();
  }

  const bool tray_now = check_tray_icon->isChecked();
  if (tray_now != tray_was_enabled) {
    tray_was_enabled = tray_now;
    emit trayIconToggled();
  }
  if (color_scheme_changed) {
    emit colorSchemeChanged(color_scheme);
  }
}

void SettingsDialog::onButtonBoxClicked(QAbstractButton *btn) {
  if (button_box->buttonRole(btn) == QDialogButtonBox::ApplyRole) {
    apply();
  } else if (button_box->buttonRole(btn) == QDialogButtonBox::AcceptRole) {
    apply();
  }
  // RejectRole: do nothing — accept()/reject() handle close.
}
