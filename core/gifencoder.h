#pragma once
// =====================================================================
//  core/gifencoder.h — GIF89a 动画编码器
//  参考 LICEcap / ScreenToGif / msf_gif 等 GIF 录制工具的思路：
//   * 帧间差分：与上一帧相同的像素用透明索引跳过，只编码变化区域；
//   * 每帧局部调色板：对变化像素做中位切分量化（最多 256 / 255 色）；
//   * 标准 LZW 压缩 + NETSCAPE2.0 无限循环扩展，流式追加帧、结束时一次落盘。
// =====================================================================

#include <QByteArray>
#include <QString>
#include <QVector>

class GifEncoder
{
public:
    GifEncoder();
    ~GifEncoder();

    // 开始编码：width / height 为输出像素尺寸（与后续 addFrame 的帧保持一致）
    bool begin(int width, int height);

    // 追加一帧（BGRA，自上而下，stride = width * 4）。
    // delayCs 为上一帧的停留时间（1/100 秒，首帧忽略）。
    // 画面与上一帧几乎一致时返回 false 且不新增帧。
    bool addFrame(const uchar *bgra, int delayCs);

    // 结束编码并写出 GIF 文件；lastDelayCs 为最后一帧停留时间（1/100 秒）
    bool finish(const QString &path, int lastDelayCs, QString *error = nullptr);

    int frameCount() const { return frames_.size(); }
    int width() const { return width_; }
    int height() const { return height_; }

private:
    struct FrameBlock {
        QByteArray data;   // 图形控制扩展 + 图像描述符 + 局部色表 + LZW 数据
        int delayCs = 10;
    };

    bool encodeFrame(const uchar *bgra, bool first, QByteArray &out);

    int width_ = 0;
    int height_ = 0;
    QByteArray previous_;      // 上一帧 RGB（每像素 3 字节），用于帧间差分
    QVector<FrameBlock> frames_;
};
