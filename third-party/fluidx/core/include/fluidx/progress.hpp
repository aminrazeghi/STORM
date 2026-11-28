#pragma once
#include <atomic>
#include <functional>
#include <stdexcept>
#include <string>

namespace fluidx {

// Progress reporting and cancellation, safe to share with a GUI thread.
// The callback is invoked from the worker thread.
class Progress {
 public:
  using Callback = std::function<void(double fraction, const std::string& stage)>;

  Progress() = default;
  explicit Progress(Callback cb) : cb_(std::move(cb)) {}

  void setCallback(Callback cb) { cb_ = std::move(cb); }
  void report(double fraction, const std::string& stage) const {
    if (cb_) cb_(fraction, stage);
  }
  void cancel() { cancelled_ = true; }
  void reset() { cancelled_ = false; }
  bool cancelled() const { return cancelled_; }
  // Throws Cancelled when cancel() was called.
  void check() const;

 private:
  Callback cb_;
  std::atomic<bool> cancelled_{false};
};

struct Cancelled : std::runtime_error {
  Cancelled() : std::runtime_error("cancelled") {}
};

struct Error : std::runtime_error {
  using std::runtime_error::runtime_error;
};

}  // namespace fluidx
