#include "phone_capture.h"
#include <cassert>
#include <cmath>

int main() {
  PhoneTake take;
  const std::int16_t input[] = { -32768, 32767, 0, 16384 };
  take.push( input, 2 );
  assert( !take.recording() && take.frames() == 0 && take.peak() == 1.0f );
  take.start();
  take.push( input, 2 );
  assert( take.frames() == 2 && take.recording() );
  assert( take.samples()[0] == -1.0f && take.samples()[3] == 0.5f );
  take.stop();
  take.push( input, 2 );
  assert( take.frames() == 2 );
  auto samples = take.take();
  assert( samples.size() == 4 && take.frames() == 0 );
  take.start();
  // A large push must stop at the limit without writing past it.
  std::vector<std::int16_t> long_input( ( PhoneTake::max_frames + 1 ) * 2, 0 );
  take.push( long_input.data(), PhoneTake::max_frames + 1 );
  assert( take.frames() == PhoneTake::max_frames && !take.recording() );
  PhoneCapture capture;
  capture.close();
  assert( !capture.is_open() );
}
