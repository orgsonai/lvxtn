#include "AnimatedPicture.h"

#include <QQuickWindow>
#include <QSGImageNode>
#include <QSGTexture>

namespace {
constexpr qsizetype most = 256 * 1024 * 1024; // 覚えておくコマの合計
}

AnimatedPicture::AnimatedPicture(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &AnimatedPicture::advance);
}

bool AnimatedPicture::moves(const QUrl &url)
{
    if (!url.isLocalFile())
        return false; // まだ何も決まっていない
    if (Apng::moves(url.toLocalFile()))
        return true;
    QImageReader reader(url.toLocalFile());
    reader.setDecideFormatFromContent(true);
    return reader.supportsAnimation() && reader.imageCount() > 1;
}

void AnimatedPicture::setSource(const QUrl &source)
{
    if (source == m_source)
        return;
    m_source = source;
    m_timer.stop();
    restart();
    m_frames.clear();
    m_bytes = 0;
    m_frame = 0;
    m_count = 0;
    m_image = {};
    if (Apng::moves(source.toLocalFile())) {
        m_count = Apng(source.toLocalFile()).count();
    } else if (!source.isEmpty()) {
        QImageReader counter(source.toLocalFile());
        counter.setDecideFormatFromContent(true);
        m_count = counter.imageCount();
    }
    emit sourceChanged();
    emit frameChanged();
    if (m_count > 0 && show(0))
        emit ready(m_image.size());
    setPlaying(m_count > 1);
    update();
}

void AnimatedPicture::restart()
{
    m_reader.reset();
    m_png.reset();
    m_next = 0;
}

bool AnimatedPicture::readNext()
{
    if (!m_reader && !m_png) {
        if (Apng::moves(m_source.toLocalFile()))
            m_png = std::make_unique<Apng>(m_source.toLocalFile());
    }
    if (!m_reader && !m_png) {
        m_reader = std::make_unique<QImageReader>(m_source.toLocalFile());
        m_reader->setDecideFormatFromContent(true);
    }
    Frame frame;
    int delay = 0;
    if (!(m_png ? m_png->read(&frame.image, &delay) : m_reader->read(&frame.image))) {
        restart();
        return false;
    }
    if (m_reader)
        delay = m_reader->nextImageDelay();
    frame.delay = delay > 10 ? delay : 100; // 0 や 1 と書いてあるものは、ブラウザと同じ 0.1 秒にする
    const int number = m_next++;
    if (!m_frames.contains(number)) {
        m_bytes += frame.image.sizeInBytes();
        m_frames.insert(number, frame);
    }
    // 多すぎたら、今のコマから遠いものを捨てる。戻る方を多めに残す
    while (m_bytes > most && m_frames.size() > 2) {
        const int first = m_frames.firstKey();
        const int last = m_frames.lastKey();
        const int victim = number - first >= last - number ? first : last;
        if (victim == number)
            break;
        m_bytes -= m_frames.take(victim).image.sizeInBytes();
    }
    return true;
}

bool AnimatedPicture::show(int frame)
{
    if (!m_frames.contains(frame)) {
        if (m_next > frame)
            restart(); // 前のコマは差分で作られるので、頭から読み直すしかない
        do {
            if (!readNext())
                return false;
        } while (m_next <= frame);
    }
    m_image = m_frames.value(frame).image;
    m_changed = true;
    if (m_frame != frame) {
        m_frame = frame;
        emit frameChanged();
    }
    if (m_playing)
        m_timer.start(m_frames.value(frame).delay);
    update();
    return true;
}

void AnimatedPicture::advance()
{
    if (m_count > 1 && !show((m_frame + 1) % m_count))
        show(0); // 途中で壊れているファイルは、読めた所までを繰り返す
}

void AnimatedPicture::setPlaying(bool playing)
{
    if (m_playing == playing || (playing && m_count < 2))
        return;
    m_playing = playing;
    if (playing)
        m_timer.start(m_frames.value(m_frame).delay);
    else
        m_timer.stop();
    emit playingChanged();
}

void AnimatedPicture::step(int direction)
{
    if (m_count < 2)
        return;
    setPlaying(false);
    show((m_frame + (direction < 0 ? m_count - 1 : 1)) % m_count);
}

void AnimatedPicture::setMirrorH(bool on)
{
    if (m_mirrorH == on)
        return;
    m_mirrorH = on;
    emit mirrorChanged();
    update();
}

void AnimatedPicture::setMirrorV(bool on)
{
    if (m_mirrorV == on)
        return;
    m_mirrorV = on;
    emit mirrorChanged();
    update();
}

QSGNode *AnimatedPicture::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGImageNode *>(old);
    if (m_image.isNull() || width() <= 0 || height() <= 0) {
        delete node;
        m_changed = true;
        return nullptr;
    }
    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        m_changed = true;
    }
    if (m_changed) {
        node->setTexture(window()->createTextureFromImage(m_image, QQuickWindow::TextureHasMipmaps));
        m_changed = false;
    }
    node->setRect(boundingRect());
    node->setSourceRect(QRectF(QPointF(), node->texture()->textureSize()));
    node->setFiltering(smooth() ? QSGTexture::Linear : QSGTexture::Nearest);
    node->setMipmapFiltering(smooth() ? QSGTexture::Linear : QSGTexture::None);
    QSGImageNode::TextureCoordinatesTransformMode mode;
    mode.setFlag(QSGImageNode::MirrorHorizontally, m_mirrorH);
    mode.setFlag(QSGImageNode::MirrorVertically, m_mirrorV);
    node->setTextureCoordinatesTransform(mode);
    return node;
}
