// OpenStallone — OpenAL streaming output for the app shell.
//
// The alternative playback backend (see --audio-backend in
// main.cpp): the GEMS player renders the same interleaved
// S16 stereo at the YM2612 native rate; this class streams
// it to the default device through a ring of OpenAL
// buffers. Only compiled when the build found OpenAL Soft
// (OPENSTALLONE_HAVE_OPENAL); the SDL stream backend is
// always available and stays the fallback.

#pragma once

#ifdef OPENSTALLONE_HAVE_OPENAL

#include <AL/al.h>
#include <AL/alc.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

class OpenAlOut {
 public:
  static constexpr int kBuffers = 6;
  static constexpr int kBufFrames = 2048;  // stereo frames per buffer

  OpenAlOut() = default;
  ~OpenAlOut() { Shutdown(); }
  OpenAlOut(const OpenAlOut&) = delete;
  OpenAlOut& operator=(const OpenAlOut&) = delete;

  // Opens the default playback device. On failure returns
  // false and Error() says why; the caller falls back to
  // the SDL stream so the session is never silenced by a
  // bad OpenAL start.
  bool Start(int sampleRate) {
    rate_ = sampleRate;
    dev_ = alcOpenDevice(nullptr);
    if (!dev_) {
      err_ = "alcOpenDevice failed";
      return false;
    }
    ctx_ = alcCreateContext(dev_, nullptr);
    if (!ctx_ || !alcMakeContextCurrent(ctx_)) {
      err_ = "alcCreateContext failed";
      Shutdown();
      return false;
    }
    const char* name = alcGetString(dev_, ALC_DEVICE_SPECIFIER);
    deviceName_ = name ? name : "default device";
    alGenSources(1, &source_);
    alGenBuffers(kBuffers, bufs_);
    if (alGetError() != AL_NO_ERROR) {
      err_ = "alGenSources/alGenBuffers failed";
      Shutdown();
      return false;
    }
    for (int i = 0; i < kBuffers; ++i) free_.push_back(bufs_[i]);
    staging_.assign(kBufFrames * 2, 0);
    ok_ = true;
    return true;
  }

  void Shutdown() {
    if (source_) {
      alSourceStop(source_);
      alDeleteSources(1, &source_);
      source_ = 0;
    }
    if (bufs_[0]) {
      alDeleteBuffers(kBuffers, bufs_);
      for (int i = 0; i < kBuffers; ++i) bufs_[i] = 0;
    }
    if (ctx_) {
      alcMakeContextCurrent(nullptr);
      alcDestroyContext(ctx_);
      ctx_ = nullptr;
    }
    if (dev_) {
      alcCloseDevice(dev_);
      dev_ = nullptr;
    }
    ok_ = false;
  }

  bool Ok() const { return ok_; }
  const std::string& Error() const { return err_; }
  const std::string& DeviceName() const { return deviceName_; }

  bool Playing() const {
    if (!ok_) return false;
    ALint st = 0;
    alGetSourcei(source_, AL_SOURCE_STATE, &st);
    return st == AL_PLAYING;
  }

  // Frames queued for playback, counting the playing
  // buffer's unconsumed tail — the number the shell's
  // top-up and log lines work with.
  int QueuedFrames() const {
    if (!ok_) return 0;
    ALint queued = 0, offset = 0;
    alGetSourcei(source_, AL_BUFFERS_QUEUED, &queued);
    alGetSourcei(source_, AL_SAMPLE_OFFSET, &offset);
    return queued * kBufFrames - offset;
  }

  // Feed interleaved stereo frames; whole buffers are
  // queued as the staging buffer fills. If no buffer is
  // free the chunk is dropped rather than stalling the
  // frame pump (the queue drains and feeding resumes).
  // Returns false only on a hard AL error.
  bool Feed(const int16_t* data, int frames) {
    if (!ok_) return false;
    int done = 0;
    while (done < frames) {
      const int room = kBufFrames - staged_;
      const int take = std::min(room, frames - done);
      std::memcpy(staging_.data() + staged_ * 2, data + done * 2,
                  static_cast<size_t>(take) * 2 * sizeof(int16_t));
      staged_ += take;
      done += take;
      if (staged_ == kBufFrames) {
        if (!FlushBuffer()) return false;
        staged_ = 0;
      }
    }
    return true;
  }

  // Once-a-second housekeeping: reclaim processed buffers
  // and restart a source that stopped with data still
  // queued (a device hiccup must not silence the session).
  void Housekeep() {
    if (!ok_) return;
    ReclaimProcessed();
    ALint queued = 0;
    alGetSourcei(source_, AL_BUFFERS_QUEUED, &queued);
    if (queued > 0 && !Playing()) alSourcePlay(source_);
  }

 private:
  void ReclaimProcessed() {
    ALint processed = 0;
    alGetSourcei(source_, AL_BUFFERS_PROCESSED, &processed);
    while (processed-- > 0) {
      ALuint b = 0;
      alSourceUnqueueBuffers(source_, 1, &b);
      if (b) free_.push_back(b);
    }
  }

  bool FlushBuffer() {
    ReclaimProcessed();
    if (free_.empty()) return true;  // drop, never stall
    const ALuint b = free_.back();
    free_.pop_back();
    alBufferData(b, AL_FORMAT_STEREO16, staging_.data(),
                 kBufFrames * 2 * static_cast<int>(sizeof(int16_t)),
                 rate_);
    alSourceQueueBuffers(source_, 1, &b);
    if (alGetError() != AL_NO_ERROR) return false;
    if (!Playing()) alSourcePlay(source_);
    return true;
  }

  ALCdevice* dev_ = nullptr;
  ALCcontext* ctx_ = nullptr;
  ALuint source_ = 0;
  ALuint bufs_[kBuffers] = {};
  std::vector<ALuint> free_;
  std::vector<int16_t> staging_;
  int staged_ = 0;
  int rate_ = 0;
  bool ok_ = false;
  std::string err_;
  std::string deviceName_;
};

#endif  // OPENSTALLONE_HAVE_OPENAL
