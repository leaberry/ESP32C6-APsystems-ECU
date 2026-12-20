#pragma once
#include <atomic>
#include <cstring>
#include <mutex>

// The AsyncTCP task can submit work while loop() is using the radio.
// Only the producer writes the arguments, before publishing Ready.
enum class Job {
  RebootInverter, Health, TestFrame, RawFrame, Files, Poll, Query, PollAll,
  TestBroker, Coordinator, Pair, GridApply, GridRead, GridRestore, Limit
};

struct Operation {
  Job job;
  int slot, watts;
  char serial[13], frame[90];
};

class Operations {
  enum State { Idle, Reserved, Ready, Running };
  std::atomic<int> state{Idle};
  Operation pending{};
public:
  bool busy() const { return state.load() != Idle; }
  bool reserve() {
    int expected = Idle;
    return state.compare_exchange_strong(expected, Reserved);
  }
  void finish() { state.store(Idle); }
  bool submit(Job job, int slot = -1, int watts = 0, const char *frame = nullptr) {
    if (!reserve()) return false;
    bool targeted = job == Job::RebootInverter || job == Job::Poll || job == Job::Query ||
                    job == Job::Pair || job == Job::Limit || job == Job::GridApply ||
                    job == Job::GridRead || job == Job::GridRestore;
    if ((targeted ? slot < 0 || slot >= inverterCount : slot != -1) ||
        (frame && strlen(frame) >= sizeof(pending.frame))) {
      finish();
      return false;
    }
    pending = {job, slot, watts, {}, {}};
    if (targeted) memcpy(pending.serial, Inv_Prop[slot].invSerial, sizeof(pending.serial));
    if (frame) strcpy(pending.frame, frame);
    if (job == Job::Pair) {
      lastPairInverter = pendingPairInverter = slot;
      lastPairSucceeded = false;
    }
    state.store(Ready);
    return true;
  }
  bool claim(Operation &out) {
    int expected = Ready;
    if (!state.compare_exchange_strong(expected, Running)) return false;
    out = pending;
    return true;
  }
  static bool current(const Operation &op) {
    return op.slot < 0 || (op.slot < inverterCount &&
           !memcmp(op.serial, Inv_Prop[op.slot].invSerial, sizeof(op.serial)));
  }
};

static Operations operations;
static std::recursive_mutex stateMutex;
using StateLock = std::unique_lock<std::recursive_mutex>;

#include "POLL_WAIT.h"

// A roster edit must exclude both operator commands and automatic polling.
struct RosterEdit {
  StateLock lock{stateMutex, std::try_to_lock};
  bool acquired = lock.owns_lock() && !pollWaiting && operations.reserve();
  ~RosterEdit() { if (acquired) operations.finish(); }
};

inline int consoleSlot(const char *s) {
  return s[0] >= '0' && s[0] <= '9' && (!s[1] || (s[1] == ';' && !s[2])) ? s[0]-'0' : -1;
}
