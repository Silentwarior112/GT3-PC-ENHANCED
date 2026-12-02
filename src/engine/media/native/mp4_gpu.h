// Optional movie frame interface. Linux decodes mod movies through FFmpeg.
#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace gt3media {

constexpr char kMp4GpuMagic[8] = {'G', 'T', '3', 'G', 'P', 'U', 0, 1};

/* A frame in the player's queue.  The magic cannot be a picture's: the first
 * pixel's alpha is at byte 3, always 0x80. */
struct Mp4GpuFrame {
    char magic[8];
    int32_t slot[2];                        /* the pictures' textures (upper, lower half; -1: none) */
    uint32_t seq[2];                        /* the pictures' numbers, never reused */
};

class Mp4GpuFrames {
public:
    /* The movie opened and its first picture decoded by the GPU, or null.
     * path: the Windows path; frames: mp4_frame_count; loop: frame 0 follows
     * the last.  Only the calling game thread waits (sched::run_outside). */
    static std::unique_ptr<Mp4GpuFrames> open(const std::string &path, int frames, bool loop);
    ~Mp4GpuFrames();
    Mp4GpuFrames(const Mp4GpuFrames &) = delete;
    Mp4GpuFrames &operator=(const Mp4GpuFrames &) = delete;

    /* Frame `index' into out: true; false while it is not ready (a moment:
     * ask again).  A frame out of the sequence (a jump) restarts there. */
    bool take(int index, Mp4GpuFrame *out);

    const std::string &path() const { return path_; }
    int width() const;
    int height() const;
    /* The picture's shape as shown: width x pixel aspect / height. */
    double aspect() const;

private:
    Mp4GpuFrames();
    struct Impl;
    std::string path_;
    std::unique_ptr<Impl> impl_;
};

/* The pictures before number seq are not needed any more (any thread). */
void mp4_gpu_keep_from(uint32_t seq);

} // namespace gt3media
