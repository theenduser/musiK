#ifndef PLAYLISTPROXYFILTERMODEL_H
#define PLAYLISTPROXYFILTERMODEL_H

#include "playlistmodel.h"
#include "modusoperandi.h"

#include <QObject>
#include <QSortFilterProxyModel>

namespace PlaylistUi {
  class ProxyFilterModel : public QSortFilterProxyModel {
    Q_OBJECT
  public:
    explicit ProxyFilterModel(QStyle *stl, const ColumnsConfig &col_cfg, ModusOperandi &modus, QObject *parent = nullptr);

    Model *activeModel() const;

    ModusOperandi &modus_operandi;

  signals:
    void appendToPlaylistAsyncFinished(std::shared_ptr<Playlist::Playlist> pl);
    void tracksReordered();

  public slots:
    void filter(const QString &term);

  private slots:
    void switchTo(ModusOperandi::ActiveMode new_mode);

  protected:
    bool filterAcceptsRow(int source_row, const QModelIndex &source_parent) const override;
    bool filterAcceptsColumn(int source_column, const QModelIndex &source_parent) const override;

  private:
    Model *localfs;
    QString filter_term;
  };
}

#endif // PLAYLISTPROXYFILTERMODEL_H
