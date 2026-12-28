#include "mainmenu.h"
#include "about_ui/aboutdialog.h"
#include "feedback_ui/feedbackform.h"

#include <QDebug>
#include <QActionGroup>
#include <QMenu>
#include <QAction>

MainMenu::MainMenu(QToolButton *btn, Config::Global &global_c, Config::Local &local_c, ModusOperandi &modus) : QObject(btn), button(btn), global_conf(global_c), local_conf(local_c), modus_operandi(modus) {
  connect(button, &QToolButton::clicked, this, &MainMenu::on_open);
}

void MainMenu::setPlaybackActions(const QList<QAction *> &actions) {
  playback_actions = actions;
}

void MainMenu::setViewActions(const QList<QAction *> &actions) {
  view_actions = actions;
}

void MainMenu::setLibraryControls(QComboBox *combo, QToolButton *settings_button) {
  library_combo = combo;
  library_settings = settings_button;
}

void MainMenu::on_open() {
  QMenu menu;

  QAction settings(tr("Settings"));
  QAction equalizer(tr("Equalizer"));
  QAction replaygain(tr("ReplayGain"));
  QAction lpog(tr("Playback log"));
  QAction about(tr("About musiK"));
  QAction quit(tr("Quit"));
  QAction feedback(tr("Got feedback?"));
  QAction mpdupdate(tr("mpd update"));

  connect(&settings, &QAction::triggered, this, &MainMenu::openSettings);
  connect(&about, &QAction::triggered, [=]() {
    AboutDialog(global_conf, local_conf).exec();
  });
  connect(&quit, &QAction::triggered, this, &MainMenu::exit);
  connect(&lpog, &QAction::triggered, this, &MainMenu::openPlaybackLog);
  connect(&feedback, &QAction::triggered, [=]() {
    FeedbackForm(local_conf).exec();
  });
#ifdef ENABLE_GAPLESS
  connect(&equalizer, &QAction::triggered, this, &MainMenu::openEqualizer);
  connect(&replaygain, &QAction::triggered, this, &MainMenu::openReplayGain);
#endif
#ifdef ENABLE_MPD_SUPPORT
  connect(&mpdupdate, &QAction::triggered, this, [=]() {
    modus_operandi.mpd_client.updateDb();
  });
#endif

  menu.addAction(&settings);
#ifdef ENABLE_GAPLESS
  menu.addAction(&equalizer);
  menu.addAction(&replaygain);
#endif
  if (library_combo != nullptr && library_combo->count() > 0) {
    menu.addSeparator();
    QMenu *libraries = menu.addMenu(tr("Library"));
    auto *group = new QActionGroup(libraries);
    for (int i = 0; i < library_combo->count(); ++i) {
      QAction *library = libraries->addAction(library_combo->itemText(i));
      library->setCheckable(true);
      library->setChecked(i == library_combo->currentIndex());
      group->addAction(library);
      connect(library, &QAction::triggered, library_combo, [=]() {
        library_combo->setCurrentIndex(i);
      });
    }
    QAction *library_settings_action = menu.addAction(tr("Library settings…"));
    connect(library_settings_action, &QAction::triggered, library_settings, &QToolButton::click);
  }
  if (!playback_actions.isEmpty()) {
    menu.addSeparator();
    for (auto *action : std::as_const(playback_actions)) {
      menu.addAction(action);
    }
  }
  if (!view_actions.isEmpty()) {
    menu.addSeparator();
    for (auto *action : std::as_const(view_actions)) {
      menu.addAction(action);
    }
  }
#ifdef ENABLE_MPD_SUPPORT
  if (modus_operandi.get() == ModusOperandi::MODUS_MPD) {
    menu.addAction(&mpdupdate);
  }
#endif
  menu.addSeparator();
  menu.addAction(&lpog);
  menu.addAction(&about);
  menu.addSeparator();
  menu.addAction(&feedback);
  menu.addSeparator();
  menu.addAction(&quit);

  int menu_width = menu.sizeHint().width();
  int x = button->width() - menu_width;
  int y = button->height();
  QPoint pos(button->mapToGlobal(QPoint(x, y)));

  button->setDown(true); // keep the button looking pressed while its menu is open
  menu.exec(pos);
  button->setDown(false);
}
