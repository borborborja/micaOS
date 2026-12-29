#pragma once
#include <atomic>
#include <stddef.h>
#include <stdint.h>

// Only the audio task attaches a receipt, inside fill(), and completes it
// after submitting that same block. Other audio sources must never count
// towards the recorder. I2S acceptance is not an acoustic measurement.
namespace HaloOutput {
constexpr unsigned blockFrames=256,duplexBlocks=5;
enum class Init : uint8_t { Ready, CodecMissing, Gpio, Memory, Bus, Codec, Task, Lock };
inline std::atomic<Init> lastInit{Init::Ready};
inline std::atomic<int> inputError{0};
enum class Fault : uint8_t { None, Amplifier, Codec, Transport, Incomplete };
struct Receipt {
  std::atomic<uint32_t> frames{0};
  std::atomic<Fault> fault{Fault::None};
  std::atomic<bool> inFlight{false};
  std::atomic<uint32_t> *position=nullptr;
  void reset() { frames=0; fault=Fault::None; }
};
inline Receipt *pending=nullptr;
inline void track(Receipt &receipt) {
  receipt.inFlight=true;
  pending=&receipt;
}
inline void complete(unsigned frames, Fault fault) {
  auto *r=pending;
  if (!r) return;
  pending=nullptr;
  if (fault==Fault::None) {
    if (r->position) *r->position+=frames;
    r->frames+=frames;
  }
  else if (r->fault==Fault::None) r->fault=fault;
  r->inFlight=false;
}

template <size_t N, class Writer>
Fault send(int16_t (&stereo)[N], const int16_t *mono, unsigned frames, Writer write) {
  static_assert(N%2==0);
  if (frames>N/2) return Fault::Transport;
  for (size_t i=0;i<N/2;++i) stereo[2*i]=stereo[2*i+1]=i<frames ? mono[i] : 0;
  // A short transfer must resume at its byte offset, never repeat the
  // start of a note. Bound retries even when the peripheral stalls.
  auto *data=reinterpret_cast<const uint8_t *>(stereo);
  size_t left=sizeof(stereo);
  for (unsigned attempt=0;attempt<3 && left;++attempt) {
    size_t written=0;
    if (!write(data,left,written) || written>left) return Fault::Transport;
    left-=written;
    data+=written;
  }
  return left ? Fault::Incomplete : Fault::None;
}
}
