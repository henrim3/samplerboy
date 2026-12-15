#include "phone_capture.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <utility>
#ifdef __linux__
#include <dlfcn.h>
#endif

void PhoneTake::start() {
  samples_.clear();
  recording_ = true;
}

void PhoneTake::stop() {
  recording_ = false;
}

void PhoneTake::push( const std::int16_t * stereo, size_t frames ) {
  peak_ = 0;
  for ( size_t i = 0; i < frames * 2; ++i )
    peak_ =
      std::max( peak_, std::abs( static_cast<float>( stereo[i] ) / 32768.0f ) );
  if ( !recording_ )
    return;
  frames = std::min( frames, max_frames - this->frames() );
  for ( size_t i = 0; i < frames * 2; ++i )
    samples_.push_back( static_cast<float>( stereo[i] ) / 32768.0f );
  if ( this->frames() == max_frames )
    recording_ = false;
}

std::vector<float> PhoneTake::take() {
  recording_ = false;
  peak_ = 0;
  return std::exchange( samples_, {} );
}

struct PhoneCapture::Impl {
#ifdef __linux__
  void * library = nullptr;
  void * pcm = nullptr;
  int ( *open )( void **, const char *, int, int ) = nullptr;
  int ( *close )( void * ) = nullptr;
  int ( *params )( void *, int, int, unsigned, unsigned, int,
                   unsigned ) = nullptr;
  long ( *read )( void *, void *, unsigned long ) = nullptr;
  int ( *recover )( void *, int, int ) = nullptr;
  const char * ( *error )( int ) = nullptr;
#endif
};

PhoneCapture::PhoneCapture() : impl_( std::make_unique<Impl>() ) {}
PhoneCapture::~PhoneCapture() {
  close();
}

bool PhoneCapture::is_open() const {
#ifdef __linux__
  return impl_->pcm != nullptr;
#else
  return false;
#endif
}

void PhoneCapture::close() {
#ifdef __linux__
  if ( impl_->pcm ) {
    impl_->close( impl_->pcm );
    impl_->pcm = nullptr;
  }
  if ( impl_->library ) {
    dlclose( impl_->library );
    *impl_ = {};
  }
#endif
}

bool PhoneCapture::open( std::string & error ) {
  close();
#ifdef __linux__
  // Match the ALSA card ID, never the system default or another microphone.
  std::string card;
  std::error_code ec;
  for ( std::filesystem::directory_iterator it( "/proc/asound", ec ), end;
        !ec && it != end; it.increment( ec ) ) {
    const auto name = it->path().filename().string();
    if ( name.size() <= 4 || name.compare( 0, 4, "card" ) != 0 ||
         name.find_first_not_of( "0123456789", 4 ) != std::string::npos )
      continue;
    std::ifstream id_file( it->path() / "id" );
    std::string id;
    std::getline( id_file, id );
    if ( id != "UAC2Gadget" )
      continue;
    if ( !card.empty() ) {
      error = "Multiple UAC2 gadgets found";
      return false;
    }
    card = name.substr( 4 );
  }
  if ( card.empty() ) {
    error = "UAC2 input not found. Start the phone launcher.";
    return false;
  }
  auto & a = *impl_;
  a.library = dlopen( "libasound.so.2", RTLD_NOW | RTLD_LOCAL );
  if ( a.library ) {
    a.open = reinterpret_cast<decltype( a.open )>(
      dlsym( a.library, "snd_pcm_open" ) );
    a.close = reinterpret_cast<decltype( a.close )>(
      dlsym( a.library, "snd_pcm_close" ) );
    a.params = reinterpret_cast<decltype( a.params )>(
      dlsym( a.library, "snd_pcm_set_params" ) );
    a.read = reinterpret_cast<decltype( a.read )>(
      dlsym( a.library, "snd_pcm_readi" ) );
    a.recover = reinterpret_cast<decltype( a.recover )>(
      dlsym( a.library, "snd_pcm_recover" ) );
    a.error = reinterpret_cast<decltype( a.error )>(
      dlsym( a.library, "snd_strerror" ) );
  }
  if ( !a.open || !a.close || !a.params || !a.read || !a.recover || !a.error ) {
    error = "ALSA capture library unavailable";
    close();
    return false;
  }
  const std::string device = "hw:" + card + ",0";
  // ALSA capture=1, nonblock=1, S16_LE=2, RW_INTERLEAVED=3.
  int result = a.open( &a.pcm, device.c_str(), 1, 1 );
  if ( result < 0 ) {
    a.pcm = nullptr;
    error = std::string( "Cannot open UAC2: " ) + a.error( result );
    close();
    return false;
  }
  result = a.params( a.pcm, 2, 3, 2, PhoneTake::sample_rate, 1, 100000 );
  if ( result < 0 ) {
    error = std::string( "Cannot configure UAC2: " ) + a.error( result );
    close();
    return false;
  }
  error.clear();
  return true;
#else
  error = "USB phone capture requires Linux on the Brick";
  return false;
#endif
}

bool PhoneCapture::poll( PhoneTake & take, std::string & error ) {
#ifdef __linux__
  if ( !impl_->pcm )
    return false;
  std::array<std::int16_t, 2048> buffer{};
  for ( int i = 0; i < 32; ++i ) {
    const long count =
      impl_->read( impl_->pcm, buffer.data(), buffer.size() / 2 );
    if ( count > 0 ) {
      take.push( buffer.data(), static_cast<size_t>( count ) );
      continue;
    }
    if ( count == 0 || count == -11 ) // EAGAIN
      return true;
    if ( count == -32 && !take.recording() &&
         impl_->recover( impl_->pcm, static_cast<int>( count ), 1 ) >= 0 )
      continue; // Recover idle monitoring after an overrun.
    if ( count == -32 && take.recording() ) {
      error = "Input overrun. Take stopped; please record again.";
      close();
      take.stop();
      return false;
    }
    error = std::string( "UAC2 capture stopped: " ) +
            impl_->error( static_cast<int>( count ) );
    close();
    take.stop();
    return false;
  }
  return true;
#else
  (void)take;
  (void)error;
  return false;
#endif
}
