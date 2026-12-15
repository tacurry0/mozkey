// Licensed under the same terms as Mozc.
#ifndef MOZC_REQUEST_REKEY_POLICY_H_
#define MOZC_REQUEST_REKEY_POLICY_H_

#include <cstdint>

namespace mozc::rekey {

// Do not infer intent from the legacy delay/minimum-length presets. Users can
// edit those independently. Absence preserves the old live/feedback settings;
// an unknown/newer value fails closed without changing the serialized config.
struct CorrectionPolicy {
  bool configured;
  uint32_t level;

  constexpr bool legacy_readings() const {
    return !configured || (level >= 1 && level <= 4);
  }
  constexpr bool manual_zenz() const { return legacy_readings(); }
  constexpr bool automatic_zenz() const {
    return !configured || (level >= 2 && level <= 4);
  }
  constexpr bool contextual_candidates() const {
    return configured && automatic_zenz();
  }
  constexpr bool strong_candidates() const {
    return contextual_candidates() && level >= 3;
  }
  constexpr bool aggressive_candidates() const {
    return configured && level == 4;
  }
};

template <typename Config>
constexpr CorrectionPolicy Policy(const Config& config) {
  return {config.has_rekey_correction_level(), config.rekey_correction_level()};
}

}  // namespace mozc::rekey
#endif  // MOZC_REQUEST_REKEY_POLICY_H_
