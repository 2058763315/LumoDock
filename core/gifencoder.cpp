#include "gifencoder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <climits>
#include <cstdint>
#include <vector>

namespace {

constexpr int kBinCount = 32768;          // 15 位色（RGB555）直方图
constexpr int kTransparentIndex = 255;    // 后续帧保留给透明（未变化像素）

inline int binOf(int r, int g, int b)
{
    return ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
}

inline void append16(QByteArray &out, int value)
{
    out.append(char(value & 0xFF));
    out.append(char((value >> 8) & 0xFF));
}

struct BinStat {
    quint64 count = 0;
    quint64 r = 0, g = 0, b = 0;
};

struct ColorBox {
    std::vector<int> bins;
    quint64 count = 0;
    quint64 sr = 0, sg = 0, sb = 0;
    int rmin = 31, rmax = 0;
    int gmin = 31, gmax = 0;
    int bmin = 31, bmax = 0;
};

void addBinToBox(ColorBox &box, int bin, const BinStat &stat)
{
    box.bins.push_back(bin);
    box.count += stat.count;
    box.sr += stat.r;
    box.sg += stat.g;
    box.sb += stat.b;
    const int r = (bin >> 10) & 31;
    const int g = (bin >> 5) & 31;
    const int b = bin & 31;
    box.rmin = qMin(box.rmin, r);
    box.rmax = qMax(box.rmax, r);
    box.gmin = qMin(box.gmin, g);
    box.gmax = qMax(box.gmax, g);
    box.bmin = qMin(box.bmin, b);
    box.bmax = qMax(box.bmax, b);
}

// 中位切分：把直方图里的颜色归并成最多 maxColors 个代表色
std::vector<uint32_t> buildPalette(const std::vector<BinStat> &hist, int maxColors)
{
    ColorBox first;
    for (int bin = 0; bin < kBinCount; ++bin) {
        if (hist[bin].count == 0) continue;
        addBinToBox(first, bin, hist[bin]);
    }
    std::vector<uint32_t> palette;
    if (first.bins.empty()) return palette;

    std::vector<ColorBox> boxes;
    boxes.push_back(std::move(first));
    while (int(boxes.size()) < maxColors) {
        // 优先切分颜色跨度最大的盒子，保证各区域色彩精度均衡
        int best = -1;
        int bestRange = 0;
        for (int i = 0; i < int(boxes.size()); ++i) {
            const ColorBox &box = boxes[i];
            if (box.bins.size() < 2) continue;
            const int range = qMax(box.rmax - box.rmin,
                                   qMax(box.gmax - box.gmin, box.bmax - box.bmin));
            if (range > bestRange) { bestRange = range; best = i; }
        }
        if (best < 0) break;

        ColorBox box = std::move(boxes[best]);
        boxes.erase(boxes.begin() + best);
        const int rr = box.rmax - box.rmin;
        const int gr = box.gmax - box.gmin;
        const int br = box.bmax - box.bmin;
        const int ch = (rr >= gr && rr >= br) ? 0 : (gr >= br ? 1 : 2);
        auto channel = [ch](int bin) {
            return ch == 0 ? ((bin >> 10) & 31)
                 : ch == 1 ? ((bin >> 5) & 31)
                           : (bin & 31);
        };
        std::sort(box.bins.begin(), box.bins.end(), [&](int a, int b) {
            const int ca = channel(a);
            const int cb = channel(b);
            if (ca != cb) return ca < cb;
            return a < b;
        });

        // 按像素数量取中位位置切开，避免大片纯色背景占据过多调色板
        const quint64 half = box.count / 2;
        quint64 acc = 0;
        size_t split = 1;
        for (size_t i = 0; i < box.bins.size(); ++i) {
            acc += hist[box.bins[i]].count;
            if (acc >= half) { split = i + 1; break; }
        }
        split = qBound<size_t>(1, split, box.bins.size() - 1);

        ColorBox left, right;
        for (size_t i = 0; i < box.bins.size(); ++i) {
            if (i < split) addBinToBox(left, box.bins[i], hist[box.bins[i]]);
            else addBinToBox(right, box.bins[i], hist[box.bins[i]]);
        }
        boxes.push_back(std::move(left));
        boxes.push_back(std::move(right));
    }

    palette.reserve(boxes.size());
    for (const ColorBox &box : boxes) {
        const quint64 n = qMax<quint64>(1, box.count);
        const int r = int(box.sr / n);
        const int g = int(box.sg / n);
        const int b = int(box.sb / n);
        palette.push_back((uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b));
    }
    return palette;
}

// GIF 标准 LZW（minCodeSize = 8，子块最大 255 字节）
void writeLzw(const std::vector<uint8_t> &indices, QByteArray &out)
{
    const int minCodeSize = 8;
    const int clearCode = 1 << minCodeSize;
    const int endCode = clearCode + 1;
    out.append(char(minCodeSize));

    constexpr int kHashSize = 8192;
    std::vector<int32_t> hashKey(kHashSize, -1);
    std::vector<int32_t> hashVal(kHashSize, 0);

    int codeSize = minCodeSize + 1;
    int nextCode = endCode + 1;
    uint32_t bitBuf = 0;
    int bitCount = 0;
    uint8_t block[255];
    int blockLen = 0;

    auto flushBlock = [&] {
        if (blockLen <= 0) return;
        out.append(char(blockLen));
        out.append(reinterpret_cast<const char *>(block), blockLen);
        blockLen = 0;
    };
    auto emitByte = [&](uint8_t byte) {
        block[blockLen++] = byte;
        if (blockLen == 255) flushBlock();
    };
    auto emitCode = [&](int code) {
        bitBuf |= uint32_t(code) << bitCount;
        bitCount += codeSize;
        while (bitCount >= 8) {
            emitByte(uint8_t(bitBuf & 0xFF));
            bitBuf >>= 8;
            bitCount -= 8;
        }
    };
    auto resetTable = [&] {
        std::fill(hashKey.begin(), hashKey.end(), -1);
        nextCode = endCode + 1;
        codeSize = minCodeSize + 1;
    };

    emitCode(clearCode);
    if (!indices.empty()) {
        int prefix = indices[0];
        for (size_t i = 1; i < indices.size(); ++i) {
            const int byte = indices[i];
            const int key = (prefix << 8) | byte;
            int slot = ((key >> 12) ^ key) & (kHashSize - 1);
            int found = -1;
            while (hashKey[slot] != -1) {
                if (hashKey[slot] == key) { found = hashVal[slot]; break; }
                slot = (slot + 1) & (kHashSize - 1);
            }
            if (found >= 0) {
                prefix = found;
                continue;
            }
            emitCode(prefix);
            if (nextCode < 4096) {
                hashKey[slot] = key;
                hashVal[slot] = nextCode;
                ++nextCode;
                // 编码器字典比解码器领先一项，因此 nextCode 超过 2^codeSize 才加宽
                if (nextCode > (1 << codeSize) && codeSize < 12) ++codeSize;
            } else {
                emitCode(clearCode);
                resetTable();
            }
            prefix = byte;
        }
        emitCode(prefix);
    }
    emitCode(endCode);
    if (bitCount > 0) emitByte(uint8_t(bitBuf & 0xFF));
    flushBlock();
    out.append(char(0));   // 子块结束符
}

} // namespace

GifEncoder::GifEncoder() = default;
GifEncoder::~GifEncoder() = default;

bool GifEncoder::begin(int width, int height)
{
    if (width <= 0 || height <= 0 || width > 65535 || height > 65535) return false;
    width_ = width;
    height_ = height;
    previous_.clear();
    frames_.clear();
    return true;
}

bool GifEncoder::addFrame(const uchar *bgra, int delayCs)
{
    if (!bgra || width_ <= 0 || height_ <= 0) return false;
    const bool first = frames_.isEmpty();
    QByteArray block;
    if (!encodeFrame(bgra, first, block)) return false;
    if (!first) frames_.last().delayCs = qBound(1, delayCs, 65535);
    FrameBlock frame;
    frame.data = std::move(block);
    frame.delayCs = 10;
    frames_.append(std::move(frame));
    return true;
}

bool GifEncoder::encodeFrame(const uchar *bgra, bool first, QByteArray &out)
{
    const int count = width_ * height_;
    const int maxColors = first ? 256 : 255;

    // 1. 找出需要重新着色的像素（首帧全部；后续帧只取与上一帧差异超过阈值的）
    std::vector<BinStat> hist(kBinCount);
    std::vector<uint8_t> changed(size_t(count), 0);
    const uchar *prev = previous_.isEmpty()
        ? nullptr : reinterpret_cast<const uchar *>(previous_.constData());
    bool any = false;
    for (int i = 0; i < count; ++i) {
        const uchar *px = bgra + size_t(i) * 4;
        const int b = px[0];
        const int g = px[1];
        const int r = px[2];
        bool diff = first || !prev;
        if (!diff) {
            const uchar *pv = prev + size_t(i) * 3;
            diff = qAbs(r - pv[0]) > 2 || qAbs(g - pv[1]) > 2 || qAbs(b - pv[2]) > 2;
        }
        if (!diff) continue;
        changed[size_t(i)] = 1;
        any = true;
        const int bin = binOf(r, g, b);
        BinStat &stat = hist[size_t(bin)];
        stat.count++;
        stat.r += quint64(r);
        stat.g += quint64(g);
        stat.b += quint64(b);
    }
    if (!any) return false;

    // 2. 中位切分得到本帧局部调色板
    const std::vector<uint32_t> palette = buildPalette(hist, maxColors);
    const int palCount = int(palette.size());
    if (palCount <= 0) return false;

    // 3. 颜色映射（15 位色缓存，避免逐像素线性搜索调色板）
    std::vector<int16_t> cache(kBinCount, -1);
    std::vector<uint8_t> indices(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        if (!changed[size_t(i)]) {
            indices[size_t(i)] = uint8_t(kTransparentIndex);
            continue;
        }
        const uchar *px = bgra + size_t(i) * 4;
        const int b = px[0];
        const int g = px[1];
        const int r = px[2];
        const int bin = binOf(r, g, b);
        int16_t idx = cache[size_t(bin)];
        if (idx < 0) {
            int best = 0;
            int bestDist = INT_MAX;
            for (int p = 0; p < palCount; ++p) {
                const uint32_t c = palette[size_t(p)];
                const int dr = r - int((c >> 16) & 0xFF);
                const int dg = g - int((c >> 8) & 0xFF);
                const int db = b - int(c & 0xFF);
                const int dist = dr * dr + dg * dg + db * db;
                if (dist < bestDist) { bestDist = dist; best = p; }
            }
            idx = int16_t(best);
            cache[size_t(bin)] = idx;
        }
        indices[size_t(i)] = uint8_t(idx);
    }

    // 4. 图形控制扩展：disposal=1（保留上一帧），后续帧启用透明索引
    out.append(char(0x21));
    out.append(char(0xF9));
    out.append(char(0x04));
    out.append(char(first ? 0x04 : 0x05));
    out.append(char(0));   // 停留时间占位，finish 时回填
    out.append(char(0));
    out.append(char(first ? 0 : kTransparentIndex));
    out.append(char(0));

    // 5. 图像描述符 + 局部色表（固定 256 项，不足补黑）
    out.append(char(0x2C));
    append16(out, 0);
    append16(out, 0);
    append16(out, width_);
    append16(out, height_);
    out.append(char(0x87));   // 使用局部色表，256 色
    for (int i = 0; i < 256; ++i) {
        const uint32_t c = i < palCount ? palette[size_t(i)] : 0;
        out.append(char((c >> 16) & 0xFF));
        out.append(char((c >> 8) & 0xFF));
        out.append(char(c & 0xFF));
    }

    // 6. LZW 压缩像素索引
    writeLzw(indices, out);

    // 7. 记录当前帧，供下一帧做差分
    previous_.resize(count * 3);
    uchar *dst = reinterpret_cast<uchar *>(previous_.data());
    for (int i = 0; i < count; ++i) {
        const uchar *px = bgra + size_t(i) * 4;
        dst[size_t(i) * 3 + 0] = px[2];
        dst[size_t(i) * 3 + 1] = px[1];
        dst[size_t(i) * 3 + 2] = px[0];
    }
    return true;
}

bool GifEncoder::finish(const QString &path, int lastDelayCs, QString *error)
{
    if (frames_.isEmpty()) {
        if (error) *error = QStringLiteral("没有可写入的画面帧");
        return false;
    }
    frames_.last().delayCs = qBound(1, lastDelayCs, 65535);

    QByteArray out;
    out.reserve(64 + frames_.size() * 4096);
    out.append("GIF89a", 6);
    append16(out, width_);
    append16(out, height_);
    out.append(char(0x70));   // 不使用全局色表，每帧自带局部色表
    out.append(char(0));
    out.append(char(0));
    // NETSCAPE2.0 扩展：无限循环播放
    out.append("\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00", 19);
    for (FrameBlock &frame : frames_) {
        if (frame.data.size() >= 8) {
            frame.data[4] = char(frame.delayCs & 0xFF);
            frame.data[5] = char((frame.delayCs >> 8) & 0xFF);
        }
        out.append(frame.data);
    }
    out.append(char(0x3B));   // 文件结束

    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = QStringLiteral("无法创建 GIF 文件：%1").arg(path);
        return false;
    }
    if (file.write(out) != out.size()) {
        if (error) *error = QStringLiteral("写入 GIF 文件失败");
        file.close();
        QFile::remove(path);
        return false;
    }
    file.close();
    return true;
}
