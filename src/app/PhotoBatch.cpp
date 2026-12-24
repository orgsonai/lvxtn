#include "PhotoBatch.h"

#include "PhotoFile.h"

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QUrl>

#include <algorithm>

PhotoBatch::PhotoBatch(QObject *parent)
    : QObject(parent)
{
    // 1 枚で数百 MB 使うこともあるので、CPU が多くても 4 枚まで
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount() / 2, 1, 4));
    m_pool.setThreadPriority(QThread::LowPriority);
}

PhotoBatch::~PhotoBatch()
{
    stop();
    m_pool.waitForDone(); // 書きかけは QSaveFile が残さない
}

PhotoEdit PhotoBatch::partOf(const PhotoEdit &edit, const QStringList &parts, int longSide)
{
    PhotoEdit made;
    if (parts.contains(QLatin1String("turn"))) {
        made.turns = edit.turns;
        made.flipH = edit.flipH;
        made.flipV = edit.flipV;
        made.tilt = edit.tilt;
    }
    if (parts.contains(QLatin1String("color")))
        made.color = edit.color;
    if (parts.contains(QLatin1String("crop")))
        made.crop = edit.crop;
    if (parts.contains(QLatin1String("marks")))
        made.marks = edit.marks;
    made.longSide = std::max(0, longSide);
    return made;
}

bool PhotoBatch::start(const QStringList &files, const QJsonObject &wanted, const QStringList &parts,
                       const QVariantMap &options, const QUrl &folder)
{
    if (running() || files.isEmpty())
        return false;
    const PhotoEdit edit = partOf(PhotoEdit::fromJson(wanted), parts, options.value(QStringLiteral("longSide")).toInt());
    m_folder = folder.toLocalFile();
    m_total = int(files.size());
    m_done = 0;
    m_problems.clear();
    m_stop = std::make_shared<std::atomic_bool>(false);
    emit changed();

    QSet<QString> taken; // これから作る名前。まだファイルが無いので、自分で覚えて重ならないようにする
    for (const QString &source : files) {
        const QFileInfo file(source);
        const QDir dir(m_folder.isEmpty() ? file.absolutePath() : m_folder);
        const PhotoFile::Options how = PhotoFile::options(options, source);
        // 元の隣に作る時は、元と見分けられる名前にする
        const bool beside = dir.absolutePath() == file.absolutePath();
        const QString base = beside ? tr("%1 編集").arg(file.completeBaseName()) : file.completeBaseName();
        const QString suffix = PhotoFile::suffixOf(how.format);
        QString target = dir.absoluteFilePath(base + QLatin1Char('.') + suffix);
        for (int i = 2; taken.contains(target) || QFileInfo::exists(target); ++i)
            target = dir.absoluteFilePath(QStringLiteral("%1 (%2).%3").arg(base).arg(i).arg(suffix));
        taken << target;

        m_pool.start([this, source, target, edit, how, stopped = m_stop] {
            if (*stopped)
                return;
            QString error;
            if (PhotoFile::animated(source)) {
                error = tr("動く画像なので飛ばしました");
            } else {
                const QByteArray out = PhotoFile::make(source, edit, how, &error);
                if (*stopped)
                    return;
                QSaveFile save(target);
                if (!out.isEmpty() && (!save.open(QIODevice::WriteOnly) || save.write(out) != out.size() || !save.commit()))
                    error = save.errorString();
            }
            QMetaObject::invokeMethod(this, [this, source, error, stopped] {
                if (*stopped)
                    return;
                ++m_done;
                if (!error.isEmpty())
                    m_problems << QFileInfo(source).fileName() + QStringLiteral(": ") + error;
                emit changed();
                if (!running())
                    emit finished(m_total - int(m_problems.size()), int(m_problems.size()));
            });
        });
    }
    return true;
}

void PhotoBatch::stop()
{
    if (!running())
        return;
    *m_stop = true;
    m_pool.clear();
    m_total = m_done; // 出来た分はそのまま残る
    emit changed();
}
