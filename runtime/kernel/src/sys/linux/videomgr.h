#ifndef __VIDEOMGR_H__
#define __VIDEOMGR_H__

#include "ltbasedefs.h"

class VideoInst {
protected:
    virtual ~VideoInst() = default;
public:
    // Draws the current frame to the screen. Returns LT_OK while the video plays.
    virtual LTRESULT DrawVideo() = 0;
    // Returns LT_OK while the video plays and LT_FINISHED at the end.
    virtual LTRESULT GetVideoStatus() = 0;
    virtual void Release() = 0;
    virtual void OnRenderTerm() {}

    CMLLNode m_Link;
};

class VideoMgr {
public:
    virtual ~VideoMgr() = default;
    // Makes a video and adds it to m_Videos.
    virtual LTRESULT CreateScreenVideo(const char *pFilename, uint32 flags, VideoInst *&pVideo);
    virtual void UpdateVideos() {}
    virtual void OnRenderInit() {}
    virtual void OnRenderTerm();

    CMultiLinkList<VideoInst*> m_Videos;
};

// Returns the movie player of the build, or a video manager that plays nothing.
extern VideoMgr* CreateVideoMgr(const char *pName);
#endif
