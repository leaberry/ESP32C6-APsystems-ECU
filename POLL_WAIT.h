#pragma once

// The main loop owns the radio. While it sleeps, let other tasks take
// snapshots but keep the inverter list stable until replies are decoded.
static bool pollWaiting = false; // guarded by stateMutex
struct PollWait {
  StateLock &lock;
  explicit PollWait(StateLock &owner) : lock(owner) {
    pollWaiting = true;
    lock.unlock();
  }
  ~PollWait() {
    lock.lock();
    pollWaiting = false;
  }
  PollWait(const PollWait &) = delete;
  PollWait &operator=(const PollWait &) = delete;
};
