#include "playback_log_ui/playbacklogdialog.h"
#include "ui_playbacklogdialog.h"
#include "track.h"

#include <QMenu>
#include <QAction>
#include <QClipboard>
#include <QDesktopServices>

PlaybackLogDialog::PlaybackLogDialog(PlaybackLogUi::Model *m, QWidget *parent) : QDialog(parent), ui(new Ui::PlaybackLogDialog), model(m) {
  ui->setupUi(this);

  ui->tableView->horizontalHeader()->setVisible(false);
  ui->tableView->verticalHeader()->setVisible(false);
  ui->tableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
  ui->tableView->setModel(model);
  ui->tableView->resizeColumnsToContents();

  connect(model, &PlaybackLogUi::Model::changed, ui->tableView, &QTableView::resizeColumnsToContents);

  setup_context_menu();
}

PlaybackLogDialog::~PlaybackLogDialog() {
  delete ui;
}

void PlaybackLogDialog::on_copy(const QPoint &pos) const {
  auto index = ui->tableView->indexAt(pos);
  auto text = model->data(index);
  qApp->clipboard()->setText(text.toString());
}

void PlaybackLogDialog::on_jumpTo(const QModelIndex &idx) {
  auto track_uid = model->itemAt(idx).track_uid;
  emit jumpToTrack(track_uid);
}

void PlaybackLogDialog::on_search(const QPoint &pos) {
  auto index = ui->tableView->indexAt(pos);
  auto text = model->data(index).toString();
  auto term = QString("https://duckduckgo.com/?q=%1").arg(QString(QUrl::toPercentEncoding(text)));
  QDesktopServices::openUrl(QUrl(term));
}

void PlaybackLogDialog::setup_context_menu() {
  ui->tableView->setContextMenuPolicy(Qt::CustomContextMenu);

  connect(ui->tableView, &QTableView::customContextMenuRequested, this, [=](const QPoint &pos) {
    if(!ui->tableView->indexAt(pos).isValid()) {
      return;
    }
    QMenu menu;
    QAction copy(tr("Copy"));
    connect(&copy, &QAction::triggered, this, [=]() {
      on_copy(pos);
    });
    QAction jump_to(tr("Jump to"));
    connect(&jump_to, &QAction::triggered, this, [=]() {
      auto index = ui->tableView->indexAt(pos);
      on_jumpTo(index);
    });
    QAction search(tr("Search on web"));
    connect(&search, &QAction::triggered, this, [=]() {
      on_search(pos);
    });

    menu.addAction(&copy);
    menu.addAction(&search);
    menu.addAction(&jump_to);
    menu.exec(ui->tableView->viewport()->mapToGlobal(pos));
  });

  connect(ui->tableView, &QTableView::doubleClicked, this, &PlaybackLogDialog::on_jumpTo);
}
