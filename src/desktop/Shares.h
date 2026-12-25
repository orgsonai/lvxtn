#pragma once

#include <QString>

#include <functional>

// NAS などを、フォルダのように見えるようにつなぐ。デスクトップの部品（KDE の kio-fuse か、GNOME などの gvfs）に頼むので、
// パスワードを聞くのも覚えるのも、デスクトップの側がする。どちらも無ければ、そう知らせるだけ
namespace Shares {
using Done = std::function<void(const QString &local, const QString &error)>;
void reach(const QString &url, const Done &done);
}
