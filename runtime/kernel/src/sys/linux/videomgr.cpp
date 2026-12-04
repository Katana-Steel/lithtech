#include "bdefs.h"
#include "videomgr.h"

#ifdef LT_VIDEO_FFMPEG
VideoMgr* CreateFFmpegVideoMgr();
#endif

LTRESULT VideoMgr::CreateScreenVideo(const char *pFilename, uint32, VideoInst *&pVideo)
{
    pVideo = nullptr;
    dsi_ConsolePrint("Video: no movie player in this build, %s does not play", pFilename);
    return LT_NOTINITIALIZED;
}

void VideoMgr::OnRenderTerm()
{
    for (MPOS pos = m_Videos; pos;)
        m_Videos.GetNext(pos)->OnRenderTerm();
}

VideoMgr* CreateVideoMgr(const char *)
{
#ifdef LT_VIDEO_FFMPEG
    return CreateFFmpegVideoMgr();
#else
    return new VideoMgr();
#endif
}
