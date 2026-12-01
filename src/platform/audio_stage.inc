// Shared SPU2 output gain, DC blocker, limiter, pause fade, and WAV dump.
struct Stage {
    float x1[2] = {0, 0}, y1[2] = {0, 0};
    float gain = 1.0f;                          /* the limiter's */
    float vol = 1.0f;                           /* the Windows volumes' (g_volume, glided) */
    float run = 1.0f;                           /* 0 while the tick step pauses (faded, kPauseFade) */
    uint32_t limited = 0;                       /* frames turned down (logged) */
    FILE *dump = nullptr;
    uint32_t dumpFrames = 0;
    uint32_t dumpSinceHeader = 0;
    std::vector<int16_t> dumpBuf;

    void open_dump()
    {
        char path[MAX_PATH];
        DWORD n = GetEnvironmentVariableA("GT3PC_AUDIO_DUMP", path, sizeof(path));
        if (n == 0 || n >= sizeof(path))
            return;
        dump = fopen(path, "wb");
        if (!dump) {
            pclog::write("audio: cannot write the dump %s", path);
            return;
        }
        dumpBuf.resize(2 * kMaxFrames);
        write_header();
        pclog::write("audio: dumping the mix to %s", path);
    }

    void write_header()
    {
        uint32_t data = dumpFrames * 4;
        uint8_t h[44];
        memcpy(h, "RIFF", 4);
        uint32_t v = 36 + data;
        memcpy(h + 4, &v, 4);
        memcpy(h + 8, "WAVEfmt ", 8);
        v = 16;
        memcpy(h + 16, &v, 4);
        uint16_t s = 1;
        memcpy(h + 20, &s, 2);              /* PCM */
        s = 2;
        memcpy(h + 22, &s, 2);              /* stereo */
        v = kRate;
        memcpy(h + 24, &v, 4);
        v = kRate * 4;
        memcpy(h + 28, &v, 4);
        s = 4;
        memcpy(h + 32, &s, 2);
        s = 16;
        memcpy(h + 34, &s, 2);
        memcpy(h + 36, "data", 4);
        memcpy(h + 40, &data, 4);
        fseek(dump, 0, SEEK_SET);
        fwrite(h, 1, sizeof(h), dump);
        fseek(dump, 0, SEEK_END);
        fflush(dump);
    }

    /* Renders `frames' 48 kHz stereo frames into out (float, after the
     * stage); now: when the first is rendered (sched::now_seconds). */
    void render(float *out, int frames, double now)
    {
        /* the tick step's pause (platform/frame_step.h): faded out, then the
         * mix stops - the voices and the BGM stream hold where they are -
         * until it runs again (faded in) */
        const bool paused = frame_step::paused();
        if (paused && run <= 0.0f) {
            memset(out, 0, sizeof(float) * 2 * (size_t)frames);
            return;
        }
        snd_native_render(out, frames, now);
        /* the game's sound at the master gain, the music files after it at
         * their own level (straight) */
        for (int i = 0; i < 2 * frames; i++)
            out[i] *= kMasterGain;
        snd_native_render_music(out, frames);
        for (int i = 0; i < frames; i++) {
            float lr[2];
            for (int c = 0; c < 2; c++) {
                const float x = out[2 * i + c];
                const float y = x - x1[c] + kDcPole * y1[c];
                x1[c] = x;
                y1[c] = y;
                lr[c] = y;
            }
            /* the limiter: stereo-linked, down at once to the ceiling, back
             * up slowly */
            const float peak = fabsf(lr[0]) > fabsf(lr[1]) ? fabsf(lr[0]) : fabsf(lr[1]);
            const float want = peak > kLimit ? kLimit / peak : 1.0f;
            if (want < gain)
                gain = want;
            else
                gain += (want - gain) * kLimitRelease;
            if (gain < 0.999f)
                limited++;
            out[2 * i] = lr[0] * gain;
            out[2 * i + 1] = lr[1] * gain;
        }
        if (dump) {
            for (int i = 0; i < 2 * frames; i++)
                dumpBuf[i] = (int16_t)lrintf(out[i] * 32767.0f);
            fwrite(dumpBuf.data(), 4, frames, dump);
            dumpFrames += frames;
            dumpSinceHeader += frames;
            if (dumpSinceHeader >= (uint32_t)kRate) {
                dumpSinceHeader = 0;
                write_header();             /* a valid file at any time: the process may just end */
            }
        }
        /* the Windows volumes kernel streaming bypasses (after the dump:
         * it keeps the game's own level) */
        const float target = g_volume.load(std::memory_order_relaxed);
        const float runTarget = paused ? 0.0f : 1.0f;
        if (vol != 1.0f || target != 1.0f || run != 1.0f || runTarget != 1.0f) {
            for (int i = 0; i < frames; i++) {
                vol += (target - vol) * kVolumeGlide;
                if (fabsf(target - vol) < 1e-5f)
                    vol = target;
                run = runTarget > run ? std::min(1.0f, run + kPauseFade) : std::max(0.0f, run - kPauseFade);
                out[2 * i] *= vol * run;
                out[2 * i + 1] *= vol * run;
            }
        }
    }
};

Stage g_stage;

