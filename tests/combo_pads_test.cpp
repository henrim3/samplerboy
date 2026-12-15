#include "sampler_soundmaker.h"
#include <cassert>

int main() {
  SamplerSoundmaker sampler;
  sampler.set_samples( std::vector<float>( 512 * 2, 1 ) );
  std::vector<SampleRegion> first_bank;
  for ( size_t i = 0; i < 16; ++i )
    first_bank.emplace_back( i * 4, ( i + 1 ) * 4 );
  sampler.set_chops( first_bank );
  std::vector<SampleRegion> remaining_banks;
  for ( size_t i = 16; i < 128; ++i )
    remaining_banks.emplace_back( i * 4, ( i + 1 ) * 4 );
  assert( sampler.add_chops( remaining_banks ) );
  for ( size_t pad = 0; pad < sampler_combo_mapping_count; ++pad )
    assert( sampler.combo_chops()[pad] == static_cast<int>( pad ) );
  assert( sampler.randomize_chop_display_order() );
  for ( size_t pad = 0; pad < sampler_combo_mapping_count; ++pad )
    assert( sampler.combo_chops()[pad] ==
            static_cast<int>( sampler.chop_at_display_index( pad ) ) );
  sampler.restore_chop_display_order();
  for ( size_t pad = 0; pad < sampler_combo_mapping_count; ++pad )
    assert( sampler.combo_chops()[pad] == static_cast<int>( pad ) );
  assert( sampler.delete_chop( 3 ) );
  assert( sampler.combo_chops()[3] == 3 );
  assert( sampler.combo_chops()[127] == -1 );
  assert( sampler.replace_chop( 0, { { 0, 2 }, { 2, 4 } } ) );
  for ( size_t pad = 0; pad < sampler_combo_mapping_count; ++pad )
    assert( sampler.combo_chops()[pad] == static_cast<int>( pad ) );
  assert( sampler.set_combo_chop( 0, 5 ) );
  assert( sampler.set_combo_chop( 1, -1 ) );
  assert( sampler.randomize_chop_display_order() );
  assert( sampler.chop_display_index( sampler.combo_chops()[0] ) == 5 );
  assert( sampler.combo_chops()[1] == -1 );
  assert( sampler.randomize_chop_display_order() );
  assert( sampler.chop_display_index( sampler.combo_chops()[0] ) == 5 );
  sampler.restore_chop_display_order();
  assert( sampler.combo_chops()[0] == 5 );
  assert( sampler.combo_chops()[1] == -1 );
  assert( sampler.delete_chop( 2 ) );
  assert( sampler.combo_chops()[0] == 4 );
  assert( sampler.combo_chops()[1] == -1 );
  assert( sampler.replace_chop( 3, { { 16, 18 }, { 18, 20 } } ) );
  assert( sampler.combo_chops()[0] == 5 );
  assert( sampler.combo_chops()[1] == -1 );

  sampler.set_chops( first_bank );
  assert( sampler.randomize_chop_display_order() );
  assert( sampler.delete_chop( 3 ) );
  assert( sampler.replace_chop( 0, { { 0, 2 }, { 2, 4 } } ) );
  assert( sampler.add_chops( { { 64, 68 } } ) );
  for ( size_t pad = 0; pad < sampler.chop_count(); ++pad )
    assert( sampler.combo_chops()[pad] ==
            static_cast<int>( sampler.chop_at_display_index( pad ) ) );
  SamplerSoundmaker restored;
  restored.share_samples( sampler );
  assert( restored.apply_state( sampler.state() ) );
  assert( restored.combo_chops() == sampler.combo_chops() );
  restored.restore_chop_display_order();
  for ( size_t pad = 0; pad < restored.chop_count(); ++pad )
    assert( restored.combo_chops()[pad] == static_cast<int>( pad ) );
}
