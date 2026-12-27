#include "image.h"

#include <QFile>
#include <QBuffer>
#include <QImageReader>
#include <QCryptographicHash>
#include <QByteArrayView>

namespace {
const qint64 kMaxBytes = 64LL * 1024 * 1024;
const qint64 kMaxPixels = 80000000LL;

// 判断一帧是否几乎全黑（用于跳过 GIF 开头的空白黑帧）
bool isMostlyBlack(const QImage &img)
{
    if (img.isNull() || img.width() <= 0 || img.height() <= 0) return true;
    const int stepX = qMax(1, img.width() / 64);
    const int stepY = qMax(1, img.height() / 64);
    int total = 0;
    int bright = 0;
    for (int y = 0; y < img.height(); y += stepY) {
        for (int x = 0; x < img.width(); x += stepX) {
            const QRgb c = img.pixel(x, y);
            ++total;
            if (qMax(qRed(c), qMax(qGreen(c), qBlue(c))) > 12) ++bright;
        }
    }
    return total == 0 || bright * 100 < total;   // 亮像素不足 1% 视为空白黑帧
}

// 从 QImage 构造 ImageContent，并做尺寸校验
ImageContent build(const QImage &full, bool fingerprint)
{
    ImageContent c;
    if (full.isNull()) return c;
    if (full.width() <= 0 || full.height() <= 0
        || static_cast<qint64>(full.width()) * full.height() > kMaxPixels) return c;
    c.pixelWidth = full.width();
    c.pixelHeight = full.height();
    c.thumbnail = ImageContent::makeThumbnail(full);
    if (fingerprint) c.fingerprint = ImageContent::fingerprintOf(full);
    return c;
}
} // namespace

QPixmap ImageContent::makeThumbnail(const QImage &full)
{
    const int maxSide = 240;
    QImage scaled = (full.width() >= full.height())
        ? full.scaledToWidth(qMin(maxSide, full.width()), Qt::SmoothTransformation)
        : full.scaledToHeight(qMin(maxSide, full.height()), Qt::SmoothTransformation);
    // 转成 ARGB32 便于统一绘制
    return QPixmap::fromImage(scaled.convertToFormat(QImage::Format_ARGB32));
}

QByteArray ImageContent::fingerprintOf(const QImage &src)
{
    if (src.isNull()) return QByteArray();
    QImage img = src.convertToFormat(QImage::Format_ARGB32);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    // 头部：宽高
    {
        const int w = img.width();
        const int h = img.height();
        QByteArray header;
        header.append(reinterpret_cast<const char *>(&w), sizeof(int));
        header.append(reinterpret_cast<const char *>(&h), sizeof(int));
        hash.addData(header);
    }
    // 采样：每 32 行取一行像素
    const int widthBytes = img.width() * 4;
    for (int y = 0; y < img.height(); y += 32) {
        const uchar *line = img.constScanLine(y);
        hash.addData(QByteArrayView(reinterpret_cast<const char *>(line), widthBytes));
    }
    return hash.result().toBase64();
}

ImageContent ImageContent::read(const QString &path, bool fingerprint)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return ImageContent();
    if (f.size() == 0 || f.size() > kMaxBytes) return ImageContent();
    QByteArray bytes = f.readAll();
    f.close();
    return decode(bytes, fingerprint);
}

ImageContent ImageContent::decode(const QByteArray &bytes, bool fingerprint)
{
    if (bytes.isEmpty() || bytes.size() > kMaxBytes) return ImageContent();
    QImage full;
    if (bytes.startsWith("GIF87a") || bytes.startsWith("GIF89a")) {
        // 动图 GIF：若开头是空白黑帧，缩略图改用第一帧有内容的画面
        QBuffer buffer;
        buffer.setData(bytes);
        if (buffer.open(QIODevice::ReadOnly)) {
            QImageReader reader(&buffer);
            const int count = reader.imageCount();
            QImage firstFrame;
            if (count > 1) {
                const int limit = qMin(count, 16);
                for (int i = 0; i < limit; ++i) {
                    const QImage frame = reader.read();
                    if (frame.isNull()) break;
                    if (firstFrame.isNull()) firstFrame = frame;
                    if (!isMostlyBlack(frame)) { full = frame; break; }
                }
            }
            if (full.isNull()) full = firstFrame;
        }
    }
    if (full.isNull() && !full.loadFromData(bytes)) return ImageContent();
    return build(full, fingerprint);
}

ImageContent ImageContent::fromImage(const QImage &full, bool fingerprint)
{
    return build(full, fingerprint);
}
