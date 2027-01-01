#include "recorder.h"

#include "screencapture.h"
#include "audiocapture.h"
#include "comptr.h"
#include "gifencoder.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <codecapi.h>

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPoint>
#include <QPointer>
#include <cstring>
#include <deque>
#include <memory>
#include <vector>

namespace {

constexpr int kAudioRate = 48000;
constexpr int kAudioBlockFrames = 960;    // 20 ms 一块
constexpr int kAudioMaxCatchUp = 4800;    // 单次最多补齐 100 ms
constexpr int kAudioGapFrames = 2400;     // 断流超过 50 ms 才用静音补齐

QString hrText(HRESULT hr)
{
    return QStringLiteral("0x%1").arg(quint32(hr), 8, 16, QLatin1Char('0'));
}

// ---------------------------------------------------------------------
//  Media Foundation 编码器：H.264 + AAC → MP4
// ---------------------------------------------------------------------
class Encoder
{
public:
    bool open(const QString &path, int width, int height, int fps, int bitrate,
              bool audio, QString *error);
    bool write(const uchar *bgra, qint64 time100ns, qint64 duration100ns,
               QString *error);
    bool writeAudio(const qint16 *pcm, int frames, qint64 time100ns,
                    qint64 duration100ns, QString *error);
    void close();
    bool hasAudio() const { return audioOk_; }

private:
    ComPtr<IMFSinkWriter> writer_;
    DWORD videoStream_ = 0;
    DWORD audioStream_ = 0;
    int width_ = 0;
    int height_ = 0;
    bool writing_ = false;
    bool audioOk_ = false;
};

bool Encoder::open(const QString &path, int width, int height, int fps, int bitrate,
                   bool audio, QString *error)
{
    close();
    width_ = width;
    height_ = height;
    audioOk_ = false;

    ComPtr<IMFAttributes> attrs;
    HRESULT hr = MFCreateAttributes(&attrs, 3);
    if (FAILED(hr)) {
        if (error) *error = QStringLiteral("无法创建编码器配置（%1）").arg(hrText(hr));
        return false;
    }
    // 允许使用显卡硬件编码（NVENC / Quick Sync / AMF），没有时系统自动退回软件编码
    attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
    attrs->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
    attrs->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);

    hr = MFCreateSinkWriterFromURL(reinterpret_cast<LPCWSTR>(path.utf16()), nullptr,
                                   attrs, &writer_);
    if (FAILED(hr) || !writer_) {
        if (error) *error = QStringLiteral("无法创建视频文件（%1）").arg(hrText(hr));
        return false;
    }

    // 输出类型：H.264；先试 High profile，个别编码器不支持时退回默认
    for (int attempt = 0; attempt < 2; ++attempt) {
        ComPtr<IMFMediaType> type;
        MFCreateMediaType(&type);
        type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        type->SetUINT32(MF_MT_AVG_BITRATE, UINT32(bitrate));
        type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        type->SetUINT32(MF_MT_MAX_KEYFRAME_SPACING, UINT32(qMax(1, fps * 2)));
        if (attempt == 0) type->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
        MFSetAttributeSize(type, MF_MT_FRAME_SIZE, UINT32(width), UINT32(height));
        MFSetAttributeRatio(type, MF_MT_FRAME_RATE, UINT32(fps), 1);
        MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        hr = writer_->AddStream(type, &videoStream_);
        if (SUCCEEDED(hr)) break;
    }
    if (FAILED(hr)) {
        if (error) *error = QStringLiteral("无法添加视频流（%1）").arg(hrText(hr));
        return false;
    }

    // 输入：BGRA（RGB32），行序自上而下；色彩转换与编码交给 MF 管线
    ComPtr<IMFMediaType> input;
    MFCreateMediaType(&input);
    input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    input->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    input->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    input->SetUINT32(MF_MT_DEFAULT_STRIDE, UINT32(width) * 4);
    MFSetAttributeSize(input, MF_MT_FRAME_SIZE, UINT32(width), UINT32(height));
    MFSetAttributeRatio(input, MF_MT_FRAME_RATE, UINT32(fps), 1);
    MFSetAttributeRatio(input, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    hr = writer_->SetInputMediaType(videoStream_, input, nullptr);
    if (FAILED(hr)) {
        if (error) *error = QStringLiteral("编码器不接受画面格式（%1）").arg(hrText(hr));
        return false;
    }

    // 音频：AAC-LC 192 kbps，输入为 48 kHz 16 bit 立体声 PCM。
    // 音频加不进去时仍然保留视频，不让整段录制失败。
    if (audio) {
        ComPtr<IMFMediaType> aac;
        MFCreateMediaType(&aac);
        aac->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        aac->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
        aac->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        aac->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kAudioRate);
        aac->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        aac->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
        aac->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0);
        aac->SetUINT32(MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION, 0x29);
        hr = writer_->AddStream(aac, &audioStream_);
        if (SUCCEEDED(hr)) {
            ComPtr<IMFMediaType> pcm;
            MFCreateMediaType(&pcm);
            pcm->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            pcm->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            pcm->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
            pcm->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kAudioRate);
            pcm->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            pcm->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
            pcm->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, kAudioRate * 4);
            hr = writer_->SetInputMediaType(audioStream_, pcm, nullptr);
            if (SUCCEEDED(hr)) audioOk_ = true;
        }
    }

    hr = writer_->BeginWriting();
    if (FAILED(hr)) {
        if (error) *error = QStringLiteral("无法开始录制（%1）").arg(hrText(hr));
        return false;
    }
    writing_ = true;
    return true;
}

bool Encoder::write(const uchar *bgra, qint64 time100ns, qint64 duration100ns,
                    QString *error)
{
    if (!writer_ || !writing_) return false;

    const DWORD size = DWORD(size_t(width_) * size_t(height_) * 4);
    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = MFCreateMemoryBuffer(size, &buffer);
    if (FAILED(hr) || !buffer) {
        if (error) *error = QStringLiteral("内存不足（%1）").arg(hrText(hr));
        return false;
    }
    BYTE *dst = nullptr;
    hr = buffer->Lock(&dst, nullptr, nullptr);
    if (FAILED(hr) || !dst) {
        if (error) *error = QStringLiteral("无法写入画面（%1）").arg(hrText(hr));
        return false;
    }
    std::memcpy(dst, bgra, size);
    buffer->Unlock();
    buffer->SetCurrentLength(size);

    ComPtr<IMFSample> sample;
    hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr) && sample) {
        sample->AddBuffer(buffer);
        sample->SetSampleTime(time100ns);
        sample->SetSampleDuration(duration100ns);
        hr = writer_->WriteSample(videoStream_, sample);
    }
    if (FAILED(hr)) {
        if (error) *error = QStringLiteral("写入视频帧失败（%1）").arg(hrText(hr));
        return false;
    }
    return true;
}

bool Encoder::writeAudio(const qint16 *pcm, int frames, qint64 time100ns,
                         qint64 duration100ns, QString *error)
{
    if (!writer_ || !writing_ || !audioOk_ || frames <= 0) return false;

    const DWORD size = DWORD(frames) * 4;   // 16 bit × 2 声道
    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = MFCreateMemoryBuffer(size, &buffer);
    if (FAILED(hr) || !buffer) {
        if (error) *error = QStringLiteral("内存不足（%1）").arg(hrText(hr));
        return false;
    }
    BYTE *dst = nullptr;
    hr = buffer->Lock(&dst, nullptr, nullptr);
    if (FAILED(hr) || !dst) {
        if (error) *error = QStringLiteral("无法写入音频（%1）").arg(hrText(hr));
        return false;
    }
    std::memcpy(dst, pcm, size);
    buffer->Unlock();
    buffer->SetCurrentLength(size);

    ComPtr<IMFSample> sample;
    hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr) && sample) {
        sample->AddBuffer(buffer);
        sample->SetSampleTime(time100ns);
        sample->SetSampleDuration(duration100ns);
        hr = writer_->WriteSample(audioStream_, sample);
    }
    if (FAILED(hr)) {
        if (error) *error = QStringLiteral("写入音频失败（%1）").arg(hrText(hr));
        return false;
    }
    return true;
}

void Encoder::close()
{
    if (writer_ && writing_) writer_->Finalize();
    writing_ = false;
    audioOk_ = false;
    videoStream_ = 0;
    audioStream_ = 0;
    writer_.reset();
}

// ---------------------------------------------------------------------
//  鼠标指针：桌面复制不包含光标，需要自己叠到画面上
// ---------------------------------------------------------------------
struct CursorState
{
    bool visible = false;
    QPoint pos;
    HCURSOR handle = nullptr;

    bool operator!=(const CursorState &o) const
    {
        return visible != o.visible || pos != o.pos || handle != o.handle;
    }
};

CursorState queryCursor()
{
    CursorState state;
    CURSORINFO info{};
    info.cbSize = sizeof(info);
    if (GetCursorInfo(&info) && (info.flags & CURSOR_SHOWING) && info.hCursor) {
        state.visible = true;
        state.pos = QPoint(int(info.ptScreenPos.x), int(info.ptScreenPos.y));
        state.handle = info.hCursor;
    }
    return state;
}

void drawCursor(HDC dc, const QRect &captureRect, const CursorState &state)
{
    if (!dc || !state.visible || !state.handle) return;

    ICONINFO icon{};
    if (!GetIconInfo(state.handle, &icon)) return;

    int width = 0;
    int height = 0;
    if (icon.hbmColor) {
        BITMAP bitmap{};
        if (GetObjectW(icon.hbmColor, sizeof(bitmap), &bitmap) > 0) {
            width = bitmap.bmWidth;
            height = bitmap.bmHeight;
        }
    }
    if (width <= 0 || height <= 0) {
        width = GetSystemMetrics(SM_CXCURSOR);
        height = GetSystemMetrics(SM_CYCURSOR);
    }

    const int x = state.pos.x() - captureRect.left() - int(icon.xHotspot);
    const int y = state.pos.y() - captureRect.top() - int(icon.yHotspot);
    if (x + width > 0 && y + height > 0 && x < captureRect.width() && y < captureRect.height())
        DrawIconEx(dc, x, y, state.handle, width, height, 0, nullptr, DI_NORMAL);

    if (icon.hbmMask) DeleteObject(icon.hbmMask);
    if (icon.hbmColor) DeleteObject(icon.hbmColor);
}

} // namespace

// =====================================================================
//  Recorder
// =====================================================================
Recorder::Recorder(const RecordOptions &options, QObject *parent)
    : QThread(parent), options_(options)
{
}

Recorder::~Recorder()
{
    requestStop();
    if (!wait(5000)) {
        terminate();
        wait();
    }
}

void Recorder::requestStop()
{
    stopRequested_.storeRelease(1);
}

void Recorder::setPaused(bool paused)
{
    pauseRequested_.storeRelease(paused ? 1 : 0);
}

void Recorder::run()
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    qint64 duration = 0;
    QString error;
    const bool ok = runInternal(&duration, &error);
    if (!ok) QFile::remove(options_.outputPath);

    if (SUCCEEDED(com)) CoUninitialize();
    emit finished(options_.outputPath, duration, ok ? QString() : error);
}

bool Recorder::runInternal(qint64 *durationMs, QString *error)
{
    Encoder encoder;
    DesktopDuplicator duplicator;
    AudioCapture *systemCapture = nullptr;
    AudioCapture *micCapture = nullptr;
    HDC screenDc = nullptr;
    HDC memDc = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ oldBitmap = nullptr;
    uchar *canvas = nullptr;
    bool mfStarted = false;
    bool ok = false;
    bool aborted = false;
    bool audioActive = false;
    qint64 lastTs = -1;
    int frameMs = 33;
    CursorState lastCursor;

    auto release = [&]{
        if (systemCapture) {
            systemCapture->requestStop();
            systemCapture->wait(2000);
            delete systemCapture;
            systemCapture = nullptr;
        }
        if (micCapture) {
            micCapture->requestStop();
            micCapture->wait(2000);
            delete micCapture;
            micCapture = nullptr;
        }
        if (memDc && oldBitmap) SelectObject(memDc, oldBitmap);
        if (dib) DeleteObject(dib);
        if (memDc) DeleteDC(memDc);
        if (screenDc) ReleaseDC(nullptr, screenDc);
        encoder.close();
        duplicator.close();
        if (mfStarted) MFShutdown();
    };

    do {
        if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_FULL))) {
            *error = QStringLiteral("无法初始化系统编码器");
            break;
        }
        mfStarted = true;

        QDir().mkpath(QFileInfo(options_.outputPath).absolutePath());
        QFile::remove(options_.outputPath);

        QString openError;
        if (!duplicator.open(options_.screenName, options_.physicalRect, &openError)) {
            *error = openError;
            break;
        }

        const int width = duplicator.width();
        const int height = duplicator.height();
        const int fps = qBound(5, options_.fps, 120);
        frameMs = qMax(1, 1000 / fps);
        // 码率按分辨率与帧率估算：标准 / 高清 / 超清
        const double bpp = options_.quality <= 0 ? 0.055
                         : options_.quality >= 2 ? 0.14 : 0.09;
        const int bitrate = int(qBound(1500000.0,
                                       double(width) * height * fps * bpp,
                                       40000000.0));
        // 打开音频设备（系统声音 / 麦克风）。任一失败都只影响音频，视频照常录
        if (options_.systemAudio) {
            systemCapture = new AudioCapture(true);
            systemCapture->start();
        }
        if (!options_.microphoneDeviceId.isEmpty()) {
            micCapture = new AudioCapture(false,
                options_.microphoneDeviceId == QLatin1String("default")
                    ? QString() : options_.microphoneDeviceId);
            micCapture->start();
        }
        if (systemCapture && !systemCapture->waitReady(900)) {
            const QString message = systemCapture->errorText();
            systemCapture->requestStop();
            systemCapture->wait(1000);
            delete systemCapture;
            systemCapture = nullptr;
            emit warning(message);
        }
        if (micCapture && !micCapture->waitReady(900)) {
            const QString message = micCapture->errorText();
            micCapture->requestStop();
            micCapture->wait(1000);
            delete micCapture;
            micCapture = nullptr;
            emit warning(message);
        }
        audioActive = systemCapture || micCapture;

        if (!encoder.open(options_.outputPath, width, height, fps, bitrate,
                          audioActive, error))
            break;

        // 画布：自上而下的 32 位 DIB。既用于叠光标，也直接作为编码输入
        screenDc = GetDC(nullptr);
        memDc = CreateCompatibleDC(screenDc);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = width;
        bmi.bmiHeader.biHeight = -height;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        dib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS,
                               reinterpret_cast<void **>(&canvas), nullptr, 0);
        if (!dib || !canvas) {
            *error = QStringLiteral("无法创建画面缓冲");
            break;
        }
        oldBitmap = SelectObject(memDc, dib);
        std::memset(canvas, 0, size_t(width) * size_t(height) * 4);

        emit started();

        QElapsedTimer clock;
        clock.start();
        qint64 pausedTotal = 0;
        qint64 pauseStart = -1;
        qint64 lastEncodeAt = -frameMs;
        int failures = 0;

        qint64 audioBaseMs = 0;      // 音频时间线的起点（不含暂停）
        qint64 audioWritten = 0;     // 已写入的音频帧数
        std::vector<float> mixA(size_t(kAudioMaxCatchUp) * 2, 0.0f);
        std::vector<float> mixB(size_t(kAudioMaxCatchUp) * 2, 0.0f);
        std::vector<qint16> pcm(size_t(kAudioMaxCatchUp) * 2, 0);

        auto discardAudio = [&]{
            if (systemCapture)
                while (systemCapture->read(mixA.data(), int(mixA.size())) > 0) {}
            if (micCapture)
                while (micCapture->read(mixB.data(), int(mixB.size())) > 0) {}
        };

        // 按时间线把两路音频混音并编码。画面静止时也要持续推进，否则声音会断。
        auto pumpAudio = [&](qint64 now) {
            if (!audioActive || !encoder.hasAudio()) return;
            const qint64 expected = (now - audioBaseMs) * kAudioRate / 1000;
            qint64 want = expected - audioWritten;
            if (want < kAudioBlockFrames) return;
            if (want > kAudioMaxCatchUp) want = kAudioMaxCatchUp;
            const int wantSamples = int(want) * 2;

            const int a = systemCapture ? systemCapture->read(mixA.data(), wantSamples) : 0;
            const int b = micCapture ? micCapture->read(mixB.data(), wantSamples) : 0;
            int n = qMax(a, b);
            // 断流超过 50 ms（系统静音 / 麦克风无输入）时用静音补齐，保持音画对齐
            if (n < wantSamples && (int(want) - n / 2) > kAudioGapFrames) n = wantSamples;
            n -= n % 2;
            if (n <= 0) return;

            for (int i = 0; i < n; ++i) {
                float value = 0.0f;
                if (i < a) value += mixA[size_t(i)];
                if (i < b) value += mixB[size_t(i)];
                value = qBound(-1.0f, value, 1.0f);
                pcm[size_t(i)] = qint16(value * 32767.0f);
            }

            const int frames = n / 2;
            int offset = 0;
            while (offset < frames) {
                const int chunk = qMin(kAudioBlockFrames, frames - offset);
                const qint64 ts = qint64(audioBaseMs) * 10000
                    + audioWritten * 10000000 / kAudioRate;
                const qint64 dur = qint64(chunk) * 10000000 / kAudioRate;
                if (!encoder.writeAudio(pcm.data() + size_t(offset) * 2, chunk,
                                        ts, dur, error)) {
                    audioActive = false;   // 音频写失败后不再重试，视频继续录
                    break;
                }
                audioWritten += chunk;
                offset += chunk;
            }
        };

        discardAudio();   // 丢掉录制开始前设备缓冲里的预录数据，保证音画同一起点

        while (stopRequested_.loadAcquire() == 0) {
            if (pauseRequested_.loadAcquire() != 0) {
                if (pauseStart < 0) pauseStart = clock.elapsed();
                // 暂停时继续取帧并立即释放，否则桌面复制会停止投递新帧
                if (duplicator.grab(50, nullptr, nullptr, nullptr)
                        == DesktopDuplicator::AccessLost) {
                    duplicator.close();
                    duplicator.open(options_.screenName, options_.physicalRect, nullptr);
                }
                continue;
            }
            if (pauseStart >= 0) {
                pausedTotal += clock.elapsed() - pauseStart;
                pauseStart = -1;
                lastEncodeAt = clock.elapsed() - pausedTotal - frameMs;
                // 音频时间线从恢复时刻重新开始，丢弃暂停期间采集的数据
                audioBaseMs = clock.elapsed() - pausedTotal;
                audioWritten = 0;
                discardAudio();
            }

            qint64 now = clock.elapsed() - pausedTotal;
            pumpAudio(now);

            const int timeout = lastTs < 0 ? 200 : frameMs;
            bool changed = false;
            QString grabError;
            const DesktopDuplicator::Result result =
                duplicator.grab(timeout, canvas, &changed, &grabError);

            if (result == DesktopDuplicator::Timeout) continue;

            if (result == DesktopDuplicator::AccessLost) {
                // 分辨率变化 / 锁屏 / 切换显示：重新建立桌面复制
                duplicator.close();
                if (!duplicator.open(options_.screenName, options_.physicalRect,
                                     &grabError)) {
                    if (++failures > 3) {
                        *error = grabError;
                        aborted = true;
                        break;
                    }
                    QThread::msleep(120);
                }
                continue;
            }
            if (result == DesktopDuplicator::Error) {
                if (++failures > 5) {
                    *error = grabError;
                    aborted = true;
                    break;
                }
                QThread::msleep(80);
                continue;
            }
            failures = 0;

            const CursorState cursor = options_.drawCursor ? queryCursor() : CursorState{};
            const bool cursorMoved = options_.drawCursor && (cursor != lastCursor);
            if (!changed && !cursorMoved) continue;   // 画面与光标都没变，不产帧

            now = clock.elapsed() - pausedTotal;
            if (lastTs >= 0 && now - lastEncodeAt < frameMs * 9 / 10)
                continue;                              // 帧率上限：多出来的帧直接丢掉

            if (options_.drawCursor && cursor.visible)
                drawCursor(memDc, duplicator.captureRect(), cursor);
            lastCursor = cursor;

            qint64 ts = now * 10000;
            if (ts <= lastTs) ts = lastTs + 10000;
            if (!encoder.write(canvas, ts, qint64(frameMs) * 10000, error)) {
                aborted = true;
                break;
            }
            lastTs = ts;
            lastEncodeAt = now;
        }

        if (!aborted && lastTs >= 0) {
            // 补最后一帧，保证视频时长覆盖到停止的那一刻
            if (pauseStart >= 0) {
                pausedTotal += clock.elapsed() - pauseStart;
                pauseStart = -1;
            }
            const qint64 endMs = qMax(clock.elapsed() - pausedTotal,
                                      lastTs / 10000 + frameMs);
            encoder.write(canvas, endMs * 10000, qint64(frameMs) * 10000, error);
            *durationMs = endMs;
            ok = true;
        } else if (!aborted && error->isEmpty()) {
            *error = QStringLiteral("没有采集到画面");
        }
    } while (false);

    release();
    return ok;
}

// =====================================================================
//  GifRecorder — GIF 录制（DXGI 桌面复制 + GIF89a 帧间差分编码）
// =====================================================================
GifRecorder::GifRecorder(const GifOptions &options, QObject *parent)
    : QThread(parent), options_(options)
{
}

GifRecorder::~GifRecorder()
{
    requestStop();
    if (!wait(5000)) {
        terminate();
        wait();
    }
}

void GifRecorder::requestStop()
{
    stopRequested_.storeRelease(1);
}

void GifRecorder::setPaused(bool paused)
{
    pauseRequested_.storeRelease(paused ? 1 : 0);
}

void GifRecorder::run()
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    qint64 duration = 0;
    QString error;
    const bool ok = runInternal(&duration, &error);
    if (!ok) QFile::remove(options_.outputPath);

    if (SUCCEEDED(com)) CoUninitialize();
    emit finished(options_.outputPath, duration, ok ? QString() : error);
}

bool GifRecorder::runInternal(qint64 *durationMs, QString *error)
{
    DesktopDuplicator duplicator;
    HDC screenDc = nullptr;
    HDC memDc = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ oldBitmap = nullptr;
    uchar *canvas = nullptr;
    GifEncoder encoder;
    bool ok = false;
    qint64 lastTs = -1;
    CursorState lastCursor;

    auto release = [&] {
        if (memDc && oldBitmap) SelectObject(memDc, oldBitmap);
        if (dib) DeleteObject(dib);
        if (memDc) DeleteDC(memDc);
        if (screenDc) ReleaseDC(nullptr, screenDc);
        duplicator.close();
    };

    do {
        QDir().mkpath(QFileInfo(options_.outputPath).absolutePath());
        QFile::remove(options_.outputPath);

        QString openError;
        if (!duplicator.open(options_.screenName, options_.physicalRect, &openError)) {
            *error = openError;
            break;
        }
        const int width = duplicator.width();
        const int height = duplicator.height();
        if (width <= 0 || height <= 0) {
            *error = QStringLiteral("无法获取录制区域画面");
            break;
        }

        const int maxSide = qBound(160, options_.maxSide, 4096);
        const qreal scale = qMin<qreal>(1.0, qreal(maxSide) / qMax(width, height));
        const int outW = qMax(1, qRound(width * scale));
        const int outH = qMax(1, qRound(height * scale));
        if (!encoder.begin(outW, outH)) {
            *error = QStringLiteral("无法初始化 GIF 编码器");
            break;
        }

        // 画布：自上而下的 32 位 DIB，既用于叠光标，也作为编码输入
        screenDc = GetDC(nullptr);
        memDc = CreateCompatibleDC(screenDc);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = width;
        bmi.bmiHeader.biHeight = -height;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        dib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS,
                               reinterpret_cast<void **>(&canvas), nullptr, 0);
        if (!dib || !canvas) {
            *error = QStringLiteral("无法创建画面缓冲");
            break;
        }
        oldBitmap = SelectObject(memDc, dib);
        std::memset(canvas, 0, size_t(width) * size_t(height) * 4);

        emit started();

        QElapsedTimer clock;
        clock.start();
        const int fps = qBound(2, options_.fps, 30);
        const int frameMs = qMax(1, 1000 / fps);
        qint64 pausedTotal = 0;
        qint64 pauseStart = -1;
        qint64 lastEmitAt = -frameMs;
        qint64 lastEmitMs = 0;
        bool emittedAny = false;
        qint64 firstGrabAt = -1;
        int failures = 0;
        std::vector<uchar> scaled;

        while (stopRequested_.loadAcquire() == 0) {
            if (pauseRequested_.loadAcquire() != 0) {
                if (pauseStart < 0) pauseStart = clock.elapsed();
                // 暂停时继续取帧并立即释放，否则桌面复制会停止投递新帧
                if (duplicator.grab(50, nullptr, nullptr, nullptr)
                        == DesktopDuplicator::AccessLost) {
                    duplicator.close();
                    duplicator.open(options_.screenName, options_.physicalRect, nullptr);
                }
                continue;
            }
            if (pauseStart >= 0) {
                pausedTotal += clock.elapsed() - pauseStart;
                pauseStart = -1;
                lastEmitAt = clock.elapsed() - pausedTotal - frameMs;
                if (emittedAny) lastEmitMs = clock.elapsed() - pausedTotal;
            }

            qint64 now = clock.elapsed() - pausedTotal;
            if (now - lastEmitAt < frameMs * 9 / 10) {
                QThread::msleep(4);
                continue;
            }

            const int timeout = lastTs < 0 ? 200 : frameMs;
            bool changed = false;
            QString grabError;
            const DesktopDuplicator::Result result =
                duplicator.grab(timeout, canvas, &changed, &grabError);
            if (result == DesktopDuplicator::Timeout) {
                // 首帧空白被丢弃后若桌面长时间没有新帧，超时后仍用当前画布兜底，
                // 避免静态画面一直等不到首帧
                if (!emittedAny && firstGrabAt >= 0
                    && clock.elapsed() - pausedTotal - firstGrabAt >= 600) {
                    now = clock.elapsed() - pausedTotal;
                } else {
                    continue;
                }
            } else if (result == DesktopDuplicator::AccessLost) {
                duplicator.close();
                if (!duplicator.open(options_.screenName, options_.physicalRect,
                                     &grabError)) {
                    if (++failures > 3) {
                        *error = grabError;
                        break;
                    }
                    QThread::msleep(120);
                }
                continue;
            } else if (result == DesktopDuplicator::Error) {
                if (++failures > 5) {
                    *error = grabError;
                    break;
                }
                QThread::msleep(80);
                continue;
            }
            failures = 0;

            now = clock.elapsed() - pausedTotal;
            const CursorState cursor = options_.drawCursor ? queryCursor() : CursorState{};
            const bool cursorMoved = options_.drawCursor && (cursor != lastCursor);
            if (!emittedAny) {
                // 桌面复制刚初始化时拿到的第一帧常是空白黑帧（桌面还没真正刷新），
                // 直接编码会导致 GIF 首帧与图片篮子缩略图全黑：先丢弃，等有真实画面再取首帧
                bool blank = true;
                const size_t pixelCount = size_t(width) * size_t(height);
                for (size_t i = 0; i < pixelCount; ++i) {
                    const uchar *px = canvas + i * 4;
                    if (px[0] | px[1] | px[2]) { blank = false; break; }
                }
                if (blank) {
                    if (firstGrabAt < 0) firstGrabAt = now;
                    if (now - firstGrabAt < 600) {
                        lastCursor = cursor;   // 丢弃空白帧，等桌面刷新后的真实画面
                        continue;
                    }
                }
            } else if (!changed && !cursorMoved) {
                continue;
            }

            if (emittedAny && now - lastEmitAt < frameMs * 9 / 10) continue;

            if (options_.drawCursor && cursor.visible)
                drawCursor(memDc, duplicator.captureRect(), cursor);
            lastCursor = cursor;

            const uchar *pixels = canvas;
            if (outW != width || outH != height) {
                QImage img(canvas, width, height, width * 4, QImage::Format_RGB32);
                const QImage small = img.scaled(outW, outH, Qt::IgnoreAspectRatio,
                                                Qt::SmoothTransformation)
                                         .convertToFormat(QImage::Format_RGB32);
                scaled.resize(size_t(outW) * size_t(outH) * 4);
                std::memcpy(scaled.data(), small.constBits(), scaled.size());
                pixels = scaled.data();
            }

            // 上一帧停留时间 = 本次新帧与上一帧的时间差（1/100 秒）
            const int delayCs = emittedAny
                ? qBound(1, int(qRound(double(now - lastEmitMs) / 10.0)), 65535) : 0;
            if (encoder.addFrame(pixels, delayCs)) {
                lastEmitMs = now;
                lastEmitAt = now;
                emittedAny = true;
                lastTs = now;
            } else {
                lastEmitAt = now;   // 仅极小幅噪点变化：不新增帧，但按帧率节流避免空转
            }
        }

        if (!emittedAny) {
            if (error->isEmpty()) *error = QStringLiteral("没有采集到画面");
            break;
        }
        const qint64 endMs = (pauseStart >= 0) ? (pauseStart - pausedTotal)
                                               : (clock.elapsed() - pausedTotal);
        const int lastDelayCs = qBound(1, int(qRound(double(endMs - lastEmitMs) / 10.0)), 65535);
        if (!encoder.finish(options_.outputPath, lastDelayCs, error)) break;
        *durationMs = endMs;
        ok = true;
    } while (false);

    release();
    return ok;
}

// =====================================================================
//  ReplayBuffer — 回溯录制（后台缓冲最近 N 秒，保存时再编码 MP4）
// =====================================================================
namespace {

constexpr int kReplayMaxSide = 1920;   // 回溯画面最大边，限制内存与压缩开销

struct ReplayFrame {
    qint64 tsMs = 0;
    QByteArray jpeg;
    QSize size;
};

struct ReplayAudioBlock {
    qint64 startMs = 0;
    QByteArray pcm;   // 16 bit 立体声 48 kHz
};

struct ReplaySnapshot {
    QString path;
    std::vector<ReplayFrame> frames;
    std::vector<ReplayAudioBlock> audio;
    qint64 clipStartMs = 0;
    qint64 endMs = 0;
    int width = 0;
    int height = 0;
    int fps = 12;
    int quality = 1;
};

bool encodeReplaySnapshot(const ReplaySnapshot &snap, qint64 *durationMs, QString *error)
{
    bool mfStarted = false;
    bool ok = false;
    Encoder encoder;
    do {
        if (snap.frames.empty() || snap.width <= 0 || snap.height <= 0) {
            *error = QCoreApplication::translate("ReplayBuffer", "回溯缓冲尚未采集到画面");
            break;
        }
        if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_FULL))) {
            *error = QCoreApplication::translate("ReplayBuffer", "无法初始化系统编码器");
            break;
        }
        mfStarted = true;
        QDir().mkpath(QFileInfo(snap.path).absolutePath());
        QFile::remove(snap.path);

        const int fps = qBound(5, snap.fps, 30);
        const double bpp = snap.quality <= 0 ? 0.055
                         : snap.quality >= 2 ? 0.14 : 0.09;
        const int bitrate = int(qBound(1500000.0,
                                       double(snap.width) * snap.height * fps * bpp,
                                       40000000.0));
        if (!encoder.open(snap.path, snap.width, snap.height, fps, bitrate,
                          !snap.audio.empty(), error))
            break;

        const qint64 frameDur = qint64(qMax(1, 1000 / fps)) * 10000;
        bool writeOk = true;
        for (size_t i = 0; i < snap.frames.size(); ++i) {
            QImage img;
            if (!img.loadFromData(snap.frames[i].jpeg, "JPG")) {
                *error = QCoreApplication::translate("ReplayBuffer", "回溯画面解码失败");
                writeOk = false;
                break;
            }
            img = img.convertToFormat(QImage::Format_RGB32);
            if (img.width() != snap.width || img.height() != snap.height)
                img = img.scaled(snap.width, snap.height, Qt::IgnoreAspectRatio,
                                 Qt::SmoothTransformation);
            const qint64 ts = qMax<qint64>(0, snap.frames[i].tsMs - snap.clipStartMs) * 10000;
            qint64 dur = frameDur;
            if (i + 1 < snap.frames.size())
                dur = qMax<qint64>(10000, (snap.frames[i + 1].tsMs - snap.frames[i].tsMs) * 10000);
            else
                dur = qMax<qint64>(frameDur, (snap.endMs - snap.frames[i].tsMs) * 10000);
            if (!encoder.write(img.constBits(), ts, dur, error)) {
                writeOk = false;
                break;
            }
        }
        if (!writeOk) break;

        const bool audioOk = !snap.audio.empty() && encoder.hasAudio();
        for (const ReplayAudioBlock &block : snap.audio) {
            if (!audioOk) break;
            const int totalFrames = int(block.pcm.size() / 4);
            int skipFrames = 0;
            if (block.startMs < snap.clipStartMs)
                skipFrames = int((snap.clipStartMs - block.startMs) * kAudioRate / 1000);
            skipFrames = qBound(0, skipFrames, totalFrames);
            const int useFrames = totalFrames - skipFrames;
            if (useFrames <= 0) continue;
            const qint16 *src = reinterpret_cast<const qint16 *>(block.pcm.constData())
                + size_t(skipFrames) * 2;
            const qint64 ts = qMax<qint64>(0, block.startMs
                + qint64(skipFrames) * 1000 / kAudioRate - snap.clipStartMs) * 10000;
            const qint64 dur = qint64(useFrames) * 10000000 / kAudioRate;
            if (!encoder.writeAudio(src, useFrames, ts, dur, error)) {
                if (error->isEmpty())
                    *error = QCoreApplication::translate("ReplayBuffer", "写入回溯音频失败");
                writeOk = false;
                break;
            }
        }
        if (!writeOk) {
            if (error->isEmpty())
                *error = QCoreApplication::translate("ReplayBuffer", "写入回溯视频失败");
            break;
        }

        encoder.close();
        *durationMs = qMax<qint64>(0, snap.endMs - snap.clipStartMs);
        ok = true;
    } while (false);

    if (!ok) {
        encoder.close();
        QFile::remove(snap.path);
    }
    if (mfStarted) MFShutdown();
    return ok;
}

} // namespace

ReplayBuffer::ReplayBuffer(const ReplayOptions &options, QObject *parent)
    : QThread(parent), options_(options)
{
}

ReplayBuffer::~ReplayBuffer()
{
    requestStop();
    if (!wait(5000)) {
        terminate();
        wait();
    }
}

void ReplayBuffer::requestStop()
{
    stopRequested_.storeRelease(1);
}

void ReplayBuffer::requestSave(const QString &outputPath, int seconds)
{
    QMutexLocker locker(&saveMutex_);
    savePath_ = outputPath;
    saveSeconds_ = qBound(1, seconds, 60);
    saveRequested_.storeRelease(1);
}

void ReplayBuffer::run()
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    DesktopDuplicator duplicator;
    AudioCapture *systemCapture = nullptr;
    AudioCapture *micCapture = nullptr;
    HDC screenDc = nullptr;
    HDC memDc = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ oldBitmap = nullptr;
    uchar *canvas = nullptr;
    std::deque<ReplayFrame> frames;
    std::deque<ReplayAudioBlock> audioBlocks;
    const QPointer<ReplayBuffer> self(this);

    auto cleanup = [&]{
        if (systemCapture) {
            systemCapture->requestStop();
            systemCapture->wait(2000);
            delete systemCapture;
            systemCapture = nullptr;
        }
        if (micCapture) {
            micCapture->requestStop();
            micCapture->wait(2000);
            delete micCapture;
            micCapture = nullptr;
        }
        if (memDc && oldBitmap) SelectObject(memDc, oldBitmap);
        if (dib) DeleteObject(dib);
        if (memDc) DeleteDC(memDc);
        if (screenDc) ReleaseDC(nullptr, screenDc);
        duplicator.close();
    };

    auto spawnSave = [&](const std::shared_ptr<ReplaySnapshot> &snap){
        QThread *worker = QThread::create([self, snap]{
            const HRESULT wcom = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            qint64 durationMs = 0;
            QString error;
            const bool ok = encodeReplaySnapshot(*snap, &durationMs, &error);
            if (SUCCEEDED(wcom)) CoUninitialize();
            QObject *ctx = QCoreApplication::instance();
            if (ctx) {
                QMetaObject::invokeMethod(ctx, [self, snap, durationMs, ok, error]{
                    if (self)
                        emit self->saved(snap->path, durationMs, ok ? QString() : error);
                }, Qt::QueuedConnection);
            }
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
    };

    do {
        QString openError;
        if (!duplicator.open(options_.screenName, options_.physicalRect, &openError)) {
            emit warning(openError);
            break;
        }
        const int width = duplicator.width();
        const int height = duplicator.height();
        if (width <= 0 || height <= 0) {
            emit warning(tr("无法获取屏幕画面"));
            break;
        }
        const qreal scale = qMin<qreal>(1.0, qreal(kReplayMaxSide) / qMax(width, height));
        const int outW = qMax(1, qRound(width * scale));
        const int outH = qMax(1, qRound(height * scale));

        if (options_.systemAudio) {
            systemCapture = new AudioCapture(true);
            systemCapture->start();
        }
        if (!options_.microphoneDeviceId.isEmpty()) {
            micCapture = new AudioCapture(false,
                options_.microphoneDeviceId == QLatin1String("default")
                    ? QString() : options_.microphoneDeviceId);
            micCapture->start();
        }
        if (systemCapture && !systemCapture->waitReady(900)) {
            const QString message = systemCapture->errorText();
            systemCapture->requestStop();
            systemCapture->wait(1000);
            delete systemCapture;
            systemCapture = nullptr;
            emit warning(message);
        }
        if (micCapture && !micCapture->waitReady(900)) {
            const QString message = micCapture->errorText();
            micCapture->requestStop();
            micCapture->wait(1000);
            delete micCapture;
            micCapture = nullptr;
            emit warning(message);
        }
        const bool audioActive = systemCapture || micCapture;

        screenDc = GetDC(nullptr);
        memDc = CreateCompatibleDC(screenDc);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = width;
        bmi.bmiHeader.biHeight = -height;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        dib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS,
                               reinterpret_cast<void **>(&canvas), nullptr, 0);
        if (!dib || !canvas) {
            emit warning(tr("无法创建回溯画面缓冲"));
            break;
        }
        oldBitmap = SelectObject(memDc, dib);
        std::memset(canvas, 0, size_t(width) * size_t(height) * 4);

        emit started();

        QElapsedTimer clock;
        clock.start();
        const int fps = qBound(5, options_.fps, 30);
        const int frameMs = qMax(1, 1000 / fps);
        const int jpegQuality = options_.quality <= 0 ? 60
                              : options_.quality >= 2 ? 88 : 75;
        // 内存中保留最长回溯时长（默认 60 秒，覆盖 1 分钟选项）再留一点余量
        const qint64 keepMs = qint64(qBound(10, options_.seconds, 120)) * 1000 + 1500;
        qint64 lastTs = -1;
        qint64 lastFrameAt = -frameMs;
        qint64 audioWritten = 0;
        int failures = 0;
        CursorState lastCursor;
        std::vector<float> mixA(size_t(kAudioMaxCatchUp) * 2, 0.0f);
        std::vector<float> mixB(size_t(kAudioMaxCatchUp) * 2, 0.0f);
        std::vector<qint16> pcm(size_t(kAudioMaxCatchUp) * 2, 0);

        auto discardAudio = [&]{
            if (systemCapture)
                while (systemCapture->read(mixA.data(), int(mixA.size())) > 0) {}
            if (micCapture)
                while (micCapture->read(mixB.data(), int(mixB.size())) > 0) {}
        };
        discardAudio();

        auto pumpAudio = [&](qint64 now) {
            if (!audioActive) return;
            const qint64 expected = now * kAudioRate / 1000;
            qint64 want = expected - audioWritten;
            if (want < kAudioBlockFrames) return;
            if (want > kAudioMaxCatchUp) want = kAudioMaxCatchUp;
            const int wantSamples = int(want) * 2;
            const int a = systemCapture ? systemCapture->read(mixA.data(), wantSamples) : 0;
            const int b = micCapture ? micCapture->read(mixB.data(), wantSamples) : 0;
            int n = qMax(a, b);
            if (n < wantSamples && (int(want) - n / 2) > kAudioGapFrames) n = wantSamples;
            n -= n % 2;
            if (n <= 0) return;
            for (int i = 0; i < n; ++i) {
                float value = 0.0f;
                if (i < a) value += mixA[size_t(i)];
                if (i < b) value += mixB[size_t(i)];
                value = qBound(-1.0f, value, 1.0f);
                pcm[size_t(i)] = qint16(value * 32767.0f);
            }
            const int total = n / 2;
            int offset = 0;
            while (offset < total) {
                const int chunk = qMin(kAudioBlockFrames, total - offset);
                ReplayAudioBlock block;
                block.startMs = audioWritten * 1000 / kAudioRate;
                block.pcm = QByteArray(
                    reinterpret_cast<const char *>(pcm.data() + size_t(offset) * 2),
                    chunk * 4);
                audioBlocks.push_back(std::move(block));
                audioWritten += chunk;
                offset += chunk;
            }
        };

        // 按请求的时长截取缓冲快照并交给独立线程编码
        auto spawnSnapshot = [&](const QString &path, int seconds, qint64 nowMs) {
            const qint64 wantMs = qint64(qBound(1, seconds, 60)) * 1000;
            const qint64 fromMs = nowMs - wantMs;
            auto snap = std::make_shared<ReplaySnapshot>();
            snap->path = path;
            snap->endMs = nowMs;
            snap->fps = fps;
            snap->quality = options_.quality;
            for (const ReplayFrame &f : frames) {
                if (f.tsMs >= fromMs) snap->frames.push_back(f);
            }
            if (snap->frames.empty() && !frames.empty()) {
                // 画面长时间静止时用最后一帧补满时长
                ReplayFrame last = frames.back();
                last.tsMs = fromMs;
                snap->frames.push_back(last);
            }
            if (!snap->frames.empty()) {
                snap->clipStartMs = snap->frames.front().tsMs;
                snap->width = snap->frames.front().size.width();
                snap->height = snap->frames.front().size.height();
                for (const ReplayAudioBlock &b : audioBlocks) {
                    const qint64 blockEnd = b.startMs
                        + qint64(b.pcm.size() / 4) * 1000 / kAudioRate;
                    if (blockEnd > snap->clipStartMs && b.startMs < nowMs)
                        snap->audio.push_back(b);
                }
            }
            spawnSave(snap);
        };

        QString pendingSavePath;
        int pendingSaveSeconds = 0;

        while (stopRequested_.loadAcquire() == 0) {
            // 处理保存请求：取最近 N 秒的快照交给独立线程编码，缓冲继续采集
            if (saveRequested_.loadAcquire() != 0) {
                QString path;
                int seconds = 10;
                {
                    QMutexLocker locker(&saveMutex_);
                    path = savePath_;
                    seconds = saveSeconds_;
                    saveRequested_.storeRelease(0);
                }
                if (!path.isEmpty()) {
                    if (frames.empty()) {
                        // 缓冲刚启动还没采到第一帧：等下一帧到达后再保存
                        pendingSavePath = path;
                        pendingSaveSeconds = seconds;
                    } else {
                        spawnSnapshot(path, seconds, clock.elapsed());
                    }
                }
            }

            const qint64 now = clock.elapsed();
            pumpAudio(now);

            // 画面静止时也要持续裁剪过旧的音频块，避免缓冲无限增长
            const qint64 audioCutoff = now - keepMs;
            while (!audioBlocks.empty()) {
                const ReplayAudioBlock &front = audioBlocks.front();
                const qint64 blockEnd = front.startMs
                    + qint64(front.pcm.size() / 4) * 1000 / kAudioRate;
                if (blockEnd < audioCutoff) audioBlocks.pop_front();
                else break;
            }

            // 帧率上限：还没到下一帧时间就先等待，不取帧；桌面复制会把期间的变化合并到下一次抓取
            if (lastTs >= 0 && now - lastFrameAt < frameMs * 9 / 10) {
                QThread::msleep(5);
                continue;
            }

            const int timeout = lastTs < 0 ? 200 : frameMs;
            bool changed = false;
            QString grabError;
            const DesktopDuplicator::Result result =
                duplicator.grab(timeout, canvas, &changed, &grabError);
            if (result == DesktopDuplicator::Timeout) continue;
            if (result == DesktopDuplicator::AccessLost) {
                duplicator.close();
                if (!duplicator.open(options_.screenName, options_.physicalRect, &grabError)) {
                    if (++failures > 3) {
                        emit warning(grabError);
                        break;
                    }
                    QThread::msleep(120);
                }
                // 分辨率变化或锁屏恢复：清空旧缓冲，避免尺寸不一致
                frames.clear();
                audioBlocks.clear();
                lastTs = -1;
                continue;
            }
            if (result == DesktopDuplicator::Error) {
                if (++failures > 5) {
                    emit warning(grabError);
                    break;
                }
                QThread::msleep(80);
                continue;
            }
            failures = 0;

            const CursorState cursor = options_.drawCursor ? queryCursor() : CursorState{};
            const bool cursorMoved = options_.drawCursor && (cursor != lastCursor);
            if (!changed && !cursorMoved) continue;
            const qint64 frameNow = clock.elapsed();

            if (options_.drawCursor && cursor.visible)
                drawCursor(memDc, duplicator.captureRect(), cursor);
            lastCursor = cursor;

            QImage frame(canvas, width, height, width * 4, QImage::Format_RGB32);
            if (scale < 1.0)
                frame = frame.scaled(outW, outH, Qt::IgnoreAspectRatio,
                                     Qt::SmoothTransformation);
            else
                frame = frame.copy();
            QByteArray jpeg;
            {
                QBuffer buffer(&jpeg);
                buffer.open(QIODevice::WriteOnly);
                if (!frame.save(&buffer, "JPG", jpegQuality)) continue;
            }
            ReplayFrame rf;
            rf.tsMs = frameNow;
            rf.size = QSize(outW, outH);
            rf.jpeg = std::move(jpeg);
            frames.push_back(std::move(rf));
            lastTs = frameNow;
            lastFrameAt = frameNow;

            const qint64 cutoff = frameNow - keepMs;
            while (!frames.empty() && frames.front().tsMs < cutoff) frames.pop_front();
            while (!audioBlocks.empty()) {
                const ReplayAudioBlock &front = audioBlocks.front();
                const qint64 endMs = front.startMs
                    + qint64(front.pcm.size() / 4) * 1000 / kAudioRate;
                if (endMs < cutoff) audioBlocks.pop_front();
                else break;
            }
            // 之前因还没采到画面而挂起的保存请求，现在可以保存了
            if (!pendingSavePath.isEmpty()) {
                spawnSnapshot(pendingSavePath, pendingSaveSeconds, frameNow);
                pendingSavePath.clear();
            }
        }
    } while (false);

    cleanup();
    if (SUCCEEDED(com)) CoUninitialize();
}
