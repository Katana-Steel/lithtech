// Plays the Bink movies of the game with the Bink decoders of FFmpeg (LGPL, linked as shared libraries).
// The picture goes to a Direct3D 9 texture (dxvk on Linux, the GL ES shim on macOS).
// The sound goes to the OpenAL context of the sound driver.

#include "bdefs.h"
#include "videomgr.h"
#include "renderstruct.h"
#include "soundmgr.h"

#include <AL/al.h>
#include <AL/alc.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <dirent.h>
#include <strings.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

// render.h defines R_OK, which unistd.h also defines.
extern RenderStruct g_Render;

namespace {

// The sound driver and the movie read the file ahead of the clock by this time.
const double kAudioLead = 0.5;
// Without sound, the movie clock follows the real time but stops during a long game frame.
const double kMaxClockStep = 0.25;
const size_t kMaxQueuedFrames = 90;
// After an underrun, the sound starts again only with this much sound queued, so it does not stutter.
const double kAudioRestart = 0.25;

// Windows opens a file without case. The retail movie files have lower case names,
// but the game asks for "Movies\DisnLogo.bik".
std::string ResolvePath(const char *pName)
{
    std::string path(pName);
    std::replace(path.begin(), path.end(), '\\', '/');
    if (access(path.c_str(), R_OK) == 0)
        return path;

    std::string out = path[0] == '/' ? "/" : "";
    size_t start = out.size();
    while (start <= path.size())
    {
        size_t end = path.find('/', start);
        if (end == std::string::npos)
            end = path.size();
        std::string part = path.substr(start, end - start);
        start = end + 1;
        if (part.empty())
            continue;

        DIR *pDir = opendir(out.empty() ? "." : out.c_str());
        if (!pDir)
            return std::string();
        std::string match;
        while (dirent *pEntry = readdir(pDir))
        {
            if (strcasecmp(pEntry->d_name, part.c_str()) == 0)
            {
                match = pEntry->d_name;
                break;
            }
        }
        closedir(pDir);
        if (match.empty())
            return std::string();
        if (!out.empty() && out.back() != '/')
            out += '/';
        out += match;
    }
    return out;
}

int ReadFromFile(void *pOpaque, uint8_t *pBuf, int size)
{
    size_t n = fread(pBuf, 1, size, static_cast<FILE*>(pOpaque));
    return n ? (int)n : AVERROR_EOF;
}

int64_t SeekFile(void *pOpaque, int64_t offset, int whence)
{
    FILE *pFile = static_cast<FILE*>(pOpaque);
    if (whence == AVSEEK_SIZE)
    {
        long cur = ftell(pFile);
        fseek(pFile, 0, SEEK_END);
        long size = ftell(pFile);
        fseek(pFile, cur, SEEK_SET);
        return size;
    }
    if (fseek(pFile, (long)offset, whence & ~AVSEEK_FORCE) != 0)
        return -1;
    return ftell(pFile);
}

uint8_t Clamp8(int v)
{
    return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

// Converts a YUV 4:2:0 frame to rows of A8R8G8B8 (BT.601).
void ConvertFrame(const AVFrame *pFrame, uint8_t *pDest, int pitch)
{
    const bool bFullRange = pFrame->color_range == AVCOL_RANGE_JPEG;
    for (int y = 0; y < pFrame->height; ++y)
    {
        const uint8_t *pY = pFrame->data[0] + (size_t)y * pFrame->linesize[0];
        const uint8_t *pU = pFrame->data[1] + (size_t)(y / 2) * pFrame->linesize[1];
        const uint8_t *pV = pFrame->data[2] + (size_t)(y / 2) * pFrame->linesize[2];
        uint32_t *pOut = reinterpret_cast<uint32_t*>(pDest + (size_t)y * pitch);
        for (int x = 0; x < pFrame->width; ++x)
        {
            int d = pU[x / 2] - 128;
            int e = pV[x / 2] - 128;
            int r, g, b;
            if (bFullRange)
            {
                int c = pY[x] * 256;
                r = (c + 359 * e + 128) >> 8;
                g = (c - 88 * d - 183 * e + 128) >> 8;
                b = (c + 454 * d + 128) >> 8;
            }
            else
            {
                int c = (pY[x] - 16) * 298;
                r = (c + 409 * e + 128) >> 8;
                g = (c - 100 * d - 208 * e + 128) >> 8;
                b = (c + 516 * d + 128) >> 8;
            }
            pOut[x] = 0xFF000000u | (uint32_t)Clamp8(r) << 16 | (uint32_t)Clamp8(g) << 8 | Clamp8(b);
        }
    }
}

class FFmpegVideoMgr;

class FFmpegVideoInst : public VideoInst
{
public:
    FFmpegVideoInst(FFmpegVideoMgr *pMgr, const std::string &name) : m_pMgr(pMgr), m_Name(name) {}

    LTRESULT Open(const std::string &path);
    LTRESULT DrawVideo() override;
    LTRESULT GetVideoStatus() override { return m_bFinished ? LT_FINISHED : LT_OK; }
    void Release() override;
    void OnRenderTerm() override { ReleaseTexture(); }

private:
    ~FFmpegVideoInst() override;

    static float GameSoundGain();
    double Clock();
    void Pump(double now);
    bool ReadPacket();
    void ReceiveVideo();
    void ReceiveAudio();
    void QueueAudio(const AVFrame *pFrame);
    void UpdateAudio();
    double QueuedAudioEnd() const;
    bool UploadFrame(IDirect3DDevice9 *pDevice);
    void DrawFrame(IDirect3DDevice9 *pDevice);
    void ReleaseTexture();
    void Finish(const char *pReason);

    FFmpegVideoMgr *m_pMgr;
    std::string m_Name;

    FILE *m_pFile = nullptr;
    AVIOContext *m_pIO = nullptr;
    AVFormatContext *m_pFormat = nullptr;
    AVCodecContext *m_pVideoCodec = nullptr;
    AVCodecContext *m_pAudioCodec = nullptr;
    int m_iVideoStream = -1;
    int m_iAudioStream = -1;
    AVPacket *m_pPacket = nullptr;
    AVFrame *m_pDecoded = nullptr;
    double m_fFrameDuration = 1.0 / 30.0;
    int64_t m_nTotalFrames = 0;

    struct QueuedFrame
    {
        AVFrame *pFrame;
        double time;
    };
    std::deque<QueuedFrame> m_Frames;
    AVFrame *m_pShown = nullptr;
    double m_fShownTime = 0.0;
    bool m_bShownDirty = false;
    bool m_bShownDrawn = false;
    int m_nFramesShown = 0;
    int m_nFramesDropped = 0;
    bool m_bInputDone = false;
    bool m_bVideoDone = false;

    bool m_bStarted = false;
    bool m_bPrimed = false;
    bool m_bFinished = false;
    std::chrono::steady_clock::time_point m_FirstTick;
    std::chrono::steady_clock::time_point m_LastTick;
    double m_fClock = 0.0;

    IDirect3DDevice9 *m_pTextureDevice = nullptr;
    IDirect3DTexture9 *m_pSysTexture = nullptr;
    IDirect3DTexture9 *m_pTexture = nullptr;

    ALuint m_Source = 0;
    float m_fGain = 1.0f;
    std::vector<ALuint> m_FreeBuffers;
    std::vector<int16_t> m_Samples;
    int m_nSampleRate = 0;
    int64_t m_nSamplesQueued = 0;
    int64_t m_nSamplesPlayed = 0;
    std::deque<ALint> m_QueuedSamples;
    int m_nUnderruns = 0;
};

class FFmpegVideoMgr : public VideoMgr
{
public:
    LTRESULT CreateScreenVideo(const char *pFilename, uint32 flags, VideoInst *&pVideo) override
    {
        pVideo = nullptr;
        std::string path = ResolvePath(pFilename);
        if (path.empty())
        {
            dsi_ConsolePrint("Video: %s not found, the movie does not play", pFilename);
            return LT_MISSINGFILE;
        }
        FFmpegVideoInst *pInst = new FFmpegVideoInst(this, pFilename);
        LTRESULT result = pInst->Open(path);
        if (result != LT_OK)
        {
            pInst->Release();
            return result;
        }
        m_Videos.AddTail(pInst, &pInst->m_Link);
        pVideo = pInst;
        return LT_OK;
    }
};

LTRESULT FFmpegVideoInst::Open(const std::string &path)
{
    m_pFile = fopen(path.c_str(), "rb");
    if (!m_pFile)
    {
        dsi_ConsolePrint("Video: cannot open %s", path.c_str());
        return LT_MISSINGFILE;
    }

    const int kBufferSize = 64 * 1024;
    uint8_t *pBuffer = static_cast<uint8_t*>(av_malloc(kBufferSize));
    m_pIO = avio_alloc_context(pBuffer, kBufferSize, 0, m_pFile, ReadFromFile, nullptr, SeekFile);
    m_pFormat = avformat_alloc_context();
    if (!m_pIO || !m_pFormat)
        return LT_OUTOFMEMORY;
    m_pFormat->pb = m_pIO;
    m_pFormat->flags |= AVFMT_FLAG_CUSTOM_IO;

    int err = avformat_open_input(&m_pFormat, "", av_find_input_format("bink"), nullptr);
    if (err < 0 || avformat_find_stream_info(m_pFormat, nullptr) < 0)
    {
        dsi_ConsolePrint("Video: %s is not a Bink file the decoder can read (%d)", path.c_str(), err);
        return LT_ERROR;
    }

    for (unsigned i = 0; i < m_pFormat->nb_streams; ++i)
    {
        AVStream *pStream = m_pFormat->streams[i];
        const AVCodec *pCodec = avcodec_find_decoder(pStream->codecpar->codec_id);
        if (!pCodec)
            continue;
        bool bVideo = pStream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && m_iVideoStream < 0;
        bool bAudio = pStream->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && m_iAudioStream < 0;
        if (!bVideo && !bAudio)
            continue;
        AVCodecContext *pContext = avcodec_alloc_context3(pCodec);
        if (!pContext || avcodec_parameters_to_context(pContext, pStream->codecpar) < 0 ||
            avcodec_open2(pContext, pCodec, nullptr) < 0)
        {
            avcodec_free_context(&pContext);
            continue;
        }
        if (bVideo)
        {
            m_pVideoCodec = pContext;
            m_iVideoStream = (int)i;
            if (pStream->avg_frame_rate.num > 0 && pStream->avg_frame_rate.den > 0)
                m_fFrameDuration = av_q2d(av_inv_q(pStream->avg_frame_rate));
            m_nTotalFrames = pStream->nb_frames;
            if (m_nTotalFrames == 0 && pStream->duration > 0)
                m_nTotalFrames = llround(pStream->duration * av_q2d(pStream->time_base) / m_fFrameDuration);
        }
        else
        {
            m_pAudioCodec = pContext;
            m_iAudioStream = (int)i;
        }
    }
    if (!m_pVideoCodec)
    {
        dsi_ConsolePrint("Video: %s has no video stream the decoder can read", path.c_str());
        return LT_ERROR;
    }

    m_pPacket = av_packet_alloc();
    m_pDecoded = av_frame_alloc();
    if (!m_pPacket || !m_pDecoded)
        return LT_OUTOFMEMORY;

    if (m_pAudioCodec && alcGetCurrentContext())
    {
        alGetError();
        alGenSources(1, &m_Source);
        if (alGetError() == AL_NO_ERROR)
        {
            alSourcei(m_Source, AL_SOURCE_RELATIVE, AL_TRUE);
            alSource3f(m_Source, AL_POSITION, 0.0f, 0.0f, 0.0f);
            m_fGain = GameSoundGain();
            alSourcef(m_Source, AL_GAIN, m_fGain);
        }
        else
        {
            m_Source = 0;
        }
    }

    // The browser page shows the game canvas when it reads this line or a "screen:" line.
    fprintf(stderr, "video: start %s\n", m_Name.c_str());
    dsi_ConsolePrint("Video: start %s, %dx%d, %.3f fps, %lld frames, sound %s", m_Name.c_str(),
        m_pVideoCodec->width, m_pVideoCodec->height, 1.0 / m_fFrameDuration, (long long)m_nTotalFrames,
        m_Source ? "OpenAL" : (m_pAudioCodec ? "off (no OpenAL context)" : "none"));
    if (m_Source)
        dsi_ConsolePrint("Video: sound gain %.2f (the game sound volume)", m_fGain);
    return LT_OK;
}

FFmpegVideoInst::~FFmpegVideoInst()
{
    if (m_Source)
    {
        alSourceStop(m_Source);
        ALint queued = 0;
        alGetSourcei(m_Source, AL_BUFFERS_QUEUED, &queued);
        while (queued-- > 0)
        {
            ALuint buffer;
            alSourceUnqueueBuffers(m_Source, 1, &buffer);
            m_FreeBuffers.push_back(buffer);
        }
        alDeleteSources(1, &m_Source);
    }
    if (!m_FreeBuffers.empty())
        alDeleteBuffers((ALsizei)m_FreeBuffers.size(), m_FreeBuffers.data());

    ReleaseTexture();
    for (QueuedFrame &frame : m_Frames)
        av_frame_free(&frame.pFrame);
    av_frame_free(&m_pShown);
    av_frame_free(&m_pDecoded);
    av_packet_free(&m_pPacket);
    avcodec_free_context(&m_pVideoCodec);
    avcodec_free_context(&m_pAudioCodec);
    avformat_close_input(&m_pFormat);
    if (m_pIO)
    {
        av_freep(&m_pIO->buffer);
        avio_context_free(&m_pIO);
    }
    if (m_pFile)
        fclose(m_pFile);
}

void FFmpegVideoInst::Release()
{
    if (m_bStarted && !m_bFinished)
        dsi_ConsolePrint("Video: stop %s at frame %d of %lld", m_Name.c_str(), m_nFramesShown, (long long)m_nTotalFrames);
    if (m_pMgr->m_Videos.FindElement(this) != BAD_INDEX)
        m_pMgr->m_Videos.RemoveAt(&m_Link);
    delete this;
}

// The movies follow the sound volume of the game, as a sound at full volume does.
float FFmpegVideoInst::GameSoundGain()
{
    float fGain = 1.0f;
    CSoundMgr *pSoundMgr = GetClientILTSoundMgrImpl();
    if (!pSoundMgr || pSoundMgr->GetVolumeMultiplier(fGain) != LT_OK)
    {
        dsi_ConsolePrint("Video: no game sound volume, the movie sound plays at full volume");
        return 1.0f;
    }
    return std::clamp(fGain, 0.0f, 1.0f);
}

// The played sound sets the clock, so a long game frame cannot move the picture away from the sound.
double FFmpegVideoInst::Clock()
{
    auto now = std::chrono::steady_clock::now();
    double step = std::min(std::chrono::duration<double>(now - m_LastTick).count(), kMaxClockStep);
    m_LastTick = now;
    ALint state = AL_STOPPED;
    if (m_Source)
        alGetSourcei(m_Source, AL_SOURCE_STATE, &state);
    if (state == AL_PLAYING && m_nSampleRate)
    {
        ALint offset = 0;
        alGetSourcei(m_Source, AL_SAMPLE_OFFSET, &offset);
        m_fClock = std::max(m_fClock, (double)(m_nSamplesPlayed + offset) / m_nSampleRate);
    }
    else
    {
        m_fClock += step;
    }
    return m_fClock;
}

void FFmpegVideoInst::Finish(const char *pReason)
{
    if (m_bFinished)
        return;
    m_bFinished = true;
    double played = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_FirstTick).count();
    dsi_ConsolePrint("Video: end %s (%s) after %.2f s, %d frames, %d of them not drawn, %.2f s of sound, %d sound underruns",
        m_Name.c_str(), pReason, played, m_nFramesShown, m_nFramesDropped,
        m_nSampleRate ? (double)m_nSamplesQueued / m_nSampleRate : 0.0, m_nUnderruns);
}

double FFmpegVideoInst::QueuedAudioEnd() const
{
    return m_nSampleRate ? (double)m_nSamplesQueued / m_nSampleRate : 0.0;
}

bool FFmpegVideoInst::ReadPacket()
{
    int err = av_read_frame(m_pFormat, m_pPacket);
    if (err < 0)
    {
        m_bInputDone = true;
        avcodec_send_packet(m_pVideoCodec, nullptr);
        if (m_pAudioCodec)
            avcodec_send_packet(m_pAudioCodec, nullptr);
        ReceiveVideo();
        ReceiveAudio();
        return false;
    }
    if (m_pPacket->stream_index == m_iVideoStream)
    {
        if (avcodec_send_packet(m_pVideoCodec, m_pPacket) == 0)
            ReceiveVideo();
    }
    else if (m_pPacket->stream_index == m_iAudioStream)
    {
        if (avcodec_send_packet(m_pAudioCodec, m_pPacket) == 0)
            ReceiveAudio();
    }
    av_packet_unref(m_pPacket);
    return true;
}

void FFmpegVideoInst::ReceiveVideo()
{
    AVRational timeBase = m_pFormat->streams[m_iVideoStream]->time_base;
    for (;;)
    {
        int err = avcodec_receive_frame(m_pVideoCodec, m_pDecoded);
        if (err == AVERROR_EOF)
        {
            m_bVideoDone = true;
            return;
        }
        if (err < 0)
            return;
        if (m_pDecoded->format != AV_PIX_FMT_YUV420P && m_pDecoded->format != AV_PIX_FMT_YUVA420P)
        {
            av_frame_unref(m_pDecoded);
            Finish("unknown pixel format");
            return;
        }
        int64_t pts = m_pDecoded->best_effort_timestamp;
        double time = pts == AV_NOPTS_VALUE ? 0.0 : pts * av_q2d(timeBase);
        m_Frames.push_back({av_frame_clone(m_pDecoded), time});
        av_frame_unref(m_pDecoded);
    }
}

void FFmpegVideoInst::ReceiveAudio()
{
    if (!m_pAudioCodec)
        return;
    while (avcodec_receive_frame(m_pAudioCodec, m_pDecoded) == 0)
    {
        if (m_Source)
            QueueAudio(m_pDecoded);
        av_frame_unref(m_pDecoded);
    }
}

void FFmpegVideoInst::QueueAudio(const AVFrame *pFrame)
{
    int channels = pFrame->ch_layout.nb_channels;
    if (channels < 1 || channels > 2 || pFrame->nb_samples <= 0)
        return;
    AVSampleFormat format = (AVSampleFormat)pFrame->format;
    bool bPlanar = av_sample_fmt_is_planar(format);
    AVSampleFormat packed = av_get_packed_sample_fmt(format);
    if (packed != AV_SAMPLE_FMT_FLT && packed != AV_SAMPLE_FMT_S16)
        return;

    m_Samples.resize((size_t)pFrame->nb_samples * channels);
    for (int i = 0; i < pFrame->nb_samples; ++i)
    {
        for (int c = 0; c < channels; ++c)
        {
            const uint8_t *pData = bPlanar ? pFrame->extended_data[c] : pFrame->extended_data[0];
            size_t index = bPlanar ? (size_t)i : (size_t)i * channels + c;
            int value;
            if (packed == AV_SAMPLE_FMT_FLT)
                value = (int)lrintf(reinterpret_cast<const float*>(pData)[index] * 32767.0f);
            else
                value = reinterpret_cast<const int16_t*>(pData)[index];
            m_Samples[(size_t)i * channels + c] = (int16_t)std::clamp(value, -32768, 32767);
        }
    }

    ALuint buffer;
    if (m_FreeBuffers.empty())
    {
        alGenBuffers(1, &buffer);
    }
    else
    {
        buffer = m_FreeBuffers.back();
        m_FreeBuffers.pop_back();
    }
    alBufferData(buffer, channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16, m_Samples.data(),
        (ALsizei)(m_Samples.size() * sizeof(int16_t)), pFrame->sample_rate);
    alSourceQueueBuffers(m_Source, 1, &buffer);
    m_nSampleRate = pFrame->sample_rate;
    m_nSamplesQueued += pFrame->nb_samples;
    m_QueuedSamples.push_back(pFrame->nb_samples);
}

void FFmpegVideoInst::UpdateAudio()
{
    if (!m_Source)
        return;
    ALint processed = 0;
    alGetSourcei(m_Source, AL_BUFFERS_PROCESSED, &processed);
    while (processed-- > 0)
    {
        ALuint buffer;
        alSourceUnqueueBuffers(m_Source, 1, &buffer);
        m_FreeBuffers.push_back(buffer);
        if (!m_QueuedSamples.empty())
        {
            m_nSamplesPlayed += m_QueuedSamples.front();
            m_QueuedSamples.pop_front();
        }
    }
    ALint queued = 0, state = AL_STOPPED;
    alGetSourcei(m_Source, AL_BUFFERS_QUEUED, &queued);
    alGetSourcei(m_Source, AL_SOURCE_STATE, &state);
    if (queued > 0 && state != AL_PLAYING)
    {
        if (state == AL_STOPPED)
        {
            const double buffered = (double)(m_nSamplesQueued - m_nSamplesPlayed) / m_nSampleRate;
            if (buffered < kAudioRestart && !m_bInputDone)
                return;
            ++m_nUnderruns;
        }
        alSourcePlay(m_Source);
    }
}

void FFmpegVideoInst::Pump(double now)
{
    while (!m_bInputDone && m_Frames.size() < kMaxQueuedFrames)
    {
        bool bNeedVideo = m_Frames.empty() || m_Frames.back().time <= now;
        bool bNeedAudio = m_Source && QueuedAudioEnd() < now + kAudioLead;
        if (!bNeedVideo && !bNeedAudio)
            break;
        ReadPacket();
    }

    while (!m_Frames.empty() && m_Frames.front().time <= now)
    {
        if (m_pShown && !m_bShownDrawn)
            ++m_nFramesDropped;
        av_frame_free(&m_pShown);
        m_pShown = m_Frames.front().pFrame;
        m_fShownTime = m_Frames.front().time;
        m_Frames.pop_front();
        m_bShownDirty = true;
        m_bShownDrawn = false;
        ++m_nFramesShown;
    }

    if (m_bInputDone && m_Frames.empty() && now >= m_fShownTime + m_fFrameDuration)
        Finish(m_bVideoDone ? "last frame" : "read error");
}

LTRESULT FFmpegVideoInst::DrawVideo()
{
    if (!m_bStarted)
    {
        m_bStarted = true;
        m_FirstTick = m_LastTick = std::chrono::steady_clock::now();
    }
    // The first call decodes and draws the first frame only. The first draw and its present can stall
    // (texture creation, program compile), so the clock and the sound start at the next call.
    if (!m_bPrimed && !m_bFinished && (m_pShown || m_bInputDone))
    {
        m_bPrimed = true;
        auto now = std::chrono::steady_clock::now();
        dsi_ConsolePrint("Video: first frame ready after %.0f ms, the clock and the sound start now",
            std::chrono::duration<double, std::milli>(now - m_FirstTick).count());
        m_FirstTick = m_LastTick = now;
    }
    if (!m_bFinished)
    {
        if (m_bPrimed)
        {
            Pump(Clock());
            UpdateAudio();
        }
        else
        {
            Pump(0.0);
        }
    }

    if (!g_Render.m_bInitted)
        return LT_OK;
    IDirect3DDevice9 *pDevice = g_Render.GetD3DDevice();
    if (!pDevice || !m_pShown)
        return LT_OK;
    if (m_pTextureDevice != pDevice)
        ReleaseTexture();
    if (m_bShownDirty || !m_pTexture)
    {
        if (!UploadFrame(pDevice))
            return LT_OK;
        m_bShownDirty = false;
    }
    DrawFrame(pDevice);
    m_bShownDrawn = true;
    return LT_OK;
}

bool FFmpegVideoInst::UploadFrame(IDirect3DDevice9 *pDevice)
{
    if (!m_pTexture)
    {
        // A render target texture, so StretchRect can scale it to the screen without a shader.
        // The GL ES shim compiles a new shader for seconds while it builds its program list at start.
        const UINT width = m_pShown->width, height = m_pShown->height;
        if (FAILED(pDevice->CreateTexture(width, height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &m_pSysTexture, nullptr)) ||
            FAILED(pDevice->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_pTexture, nullptr)))
        {
            ReleaseTexture();
            Finish("cannot make the video textures");
            return false;
        }
        m_pTextureDevice = pDevice;
    }

    D3DLOCKED_RECT locked;
    if (FAILED(m_pSysTexture->LockRect(0, &locked, nullptr, 0)))
        return false;
    ConvertFrame(m_pShown, static_cast<uint8_t*>(locked.pBits), locked.Pitch);
    m_pSysTexture->UnlockRect(0);

    IDirect3DSurface9 *pSource = nullptr, *pDest = nullptr;
    bool bOk = SUCCEEDED(m_pSysTexture->GetSurfaceLevel(0, &pSource)) && SUCCEEDED(m_pTexture->GetSurfaceLevel(0, &pDest)) &&
               SUCCEEDED(pDevice->UpdateSurface(pSource, nullptr, pDest, nullptr));
    if (pSource)
        pSource->Release();
    if (pDest)
        pDest->Release();
    return bOk;
}

void FFmpegVideoInst::DrawFrame(IDirect3DDevice9 *pDevice)
{
    RenderStruct *pRender = &g_Render;
    if (!pRender->IsIn3D() && pRender->Start3D())
    {
        LTRGBColor black;
        black.dwordVal = 0;
        pRender->Clear(nullptr, CLEARSCREEN_SCREEN, black);
        pRender->End3D();
    }

    // Fit the movie to the screen and keep its aspect ratio.
    const LONG screenWidth = (LONG)pRender->m_Width, screenHeight = (LONG)pRender->m_Height;
    LONG width = screenWidth;
    LONG height = width * m_pShown->height / m_pShown->width;
    if (height > screenHeight)
    {
        height = screenHeight;
        width = height * m_pShown->width / m_pShown->height;
    }
    const RECT source = {0, 0, m_pShown->width, m_pShown->height};
    RECT dest;
    dest.left = (screenWidth - width) / 2;
    dest.top = (screenHeight - height) / 2;
    dest.right = dest.left + width;
    dest.bottom = dest.top + height;

    IDirect3DSurface9 *pSource = nullptr, *pTarget = nullptr;
    if (SUCCEEDED(m_pTexture->GetSurfaceLevel(0, &pSource)) && SUCCEEDED(pDevice->GetRenderTarget(0, &pTarget)))
        pDevice->StretchRect(pSource, &source, pTarget, &dest, D3DTEXF_LINEAR);
    if (pSource)
        pSource->Release();
    if (pTarget)
        pTarget->Release();
}

void FFmpegVideoInst::ReleaseTexture()
{
    if (m_pTexture)
        m_pTexture->Release();
    if (m_pSysTexture)
        m_pSysTexture->Release();
    m_pTexture = nullptr;
    m_pSysTexture = nullptr;
    m_pTextureDevice = nullptr;
    m_bShownDirty = true;
}

} // namespace

VideoMgr* CreateFFmpegVideoMgr()
{
    return new FFmpegVideoMgr();
}
