#pragma once

#include "MpvPlayer.h"

#include <QQuickFramebufferObject>
#include <QtQml/qqmlregistration.h>

// MpvPlayer の映像を窓の中に出す部品。player は作る時に 1 度だけ渡す。
class MpvVideoItem : public QQuickFramebufferObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(MpvPlayer *player READ player WRITE setPlayer NOTIFY playerChanged REQUIRED)

public:
    explicit MpvVideoItem(QQuickItem *parent = nullptr);
    ~MpvVideoItem() override;

    MpvPlayer *player() const { return m_player; }
    void setPlayer(MpvPlayer *player);

    Renderer *createRenderer() const override;

signals:
    void playerChanged();

protected:
    void itemChange(ItemChange change, const ItemChangeData &data) override;

private:
    void checkWindow();

    MpvPlayer *m_player = nullptr;
    std::shared_ptr<MpvCore> m_core;
};
