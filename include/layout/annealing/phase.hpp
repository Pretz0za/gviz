#pragma once

#include "config/configuration.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

inline constexpr uint8_t kAnnealingPhaseCount = 5;

struct AnnealingPhase {
  double temperature = 0.0;
  double attraction = 1.0;
  double damping = 1.0;
  double durationFraction = 0.0;
  // 0 means no edge-cutting for this phase; the paper only ever turns this
  // on for the expansion and cool-down phases, so every other default phase
  // simply carries 0 here rather than needing a separate enable flag.
  double edgeCuttingFraction = 0.0;
  bool densityGridEnabled = true;
};

using AnnealingPhaseSet = std::array<AnnealingPhase, kAnnealingPhaseCount>;

// Durations/temperature/attraction/damping below are this implementation's
// own defaults, chosen to match the paper's qualitative ordering (section 3:
// expansion moves most, liquid next, cool-down/crunch/simmer restrict
// movement; crunch/simmer run at ~1/4 the temperature of the other three) --
// the paper documents relative behavior and the 25/25/25/10/15 duration
// split, not the absolute numbers themselves.
inline AnnealingPhaseSet DefaultAnnealingPhases() {
  return {{
      {100.0, 0.8, 0.1, 0.25, 0.0, true},   // liquid
      {100.0, 1.2, 0.4, 0.25, 0.8, true},   // expansion
      {100.0, 1.0, 1.0, 0.25, 0.8, true},   // cool-down
      {25.0, 1.0, 1.0, 0.10, 0.0, true},    // crunch
      {25.0, 0.5, 1.0, 0.15, 0.0, false},   // simmer
  }};
}

// Used for intermediate multilevel refinement levels: skip liquid, minimize
// expansion, drop simmer entirely (section 3.3).
inline AnnealingPhaseSet DefaultRefinementPhases() {
  return {{
      {100.0, 0.8, 0.1, 0.00, 0.0, true},   // liquid (skipped)
      {100.0, 1.2, 0.4, 0.05, 0.8, true},   // expansion (minimized)
      {100.0, 1.0, 1.0, 0.60, 0.8, true},   // cool-down
      {25.0, 1.0, 1.0, 0.35, 0.0, true},    // crunch
      {25.0, 0.5, 1.0, 0.00, 0.0, false},   // simmer (dropped)
  }};
}

// Used for the final (original, finest) level: same refinement shape as
// above but with the simmer phase restored and more aggressive edge-cutting
// on expansion/cool-down (section 3.3).
inline AnnealingPhaseSet DefaultFinalLevelPhases() {
  return {{
      {100.0, 0.8, 0.1, 0.00, 0.0, true},   // liquid (skipped)
      {100.0, 1.2, 0.4, 0.05, 1.0, true},   // expansion (minimized, aggressive cut)
      {100.0, 1.0, 1.0, 0.45, 1.0, true},   // cool-down (aggressive cut)
      {25.0, 1.0, 1.0, 0.35, 0.0, true},    // crunch
      {25.0, 0.5, 1.0, 0.15, 0.0, false},   // simmer
  }};
}

// Forces every phase that already cuts edges up to maximal cutting, used for
// the proxy layout pass that precedes average-link clustering (section 3.4
// specifies this pass uses "maximum edge-cutting").
inline AnnealingPhaseSet MaxEdgeCuttingPhases(AnnealingPhaseSet phases) {
  for (AnnealingPhase &phase : phases)
    if (phase.edgeCuttingFraction > 0.0)
      phase.edgeCuttingFraction = 1.0;
  return phases;
}

// Appends six ConfigFields per phase in the set, generically over the array
// -- callers never branch on which named phase they're looking at.
inline void AppendAnnealingPhaseFields(std::vector<ConfigField> &fields,
                                       const std::string &setLabel,
                                       AnnealingPhaseSet &phases) {
  static constexpr const char *kPhaseLabels[kAnnealingPhaseCount] = {
      "Liquid", "Expansion", "Cool-Down", "Crunch", "Simmer"};

  for (uint8_t i = 0; i < kAnnealingPhaseCount; i++) {
    std::string prefix = setLabel + " " + kPhaseLabels[i] + " ";
    AnnealingPhase &phase = phases[i];
    fields.push_back({prefix + "Temperature", &phase.temperature,
                      ConfigFieldType::Double, 0.0, 2000.0});
    fields.push_back({prefix + "Attraction", &phase.attraction,
                      ConfigFieldType::Double, 0.0, 10.0});
    fields.push_back({prefix + "Damping", &phase.damping,
                      ConfigFieldType::Double, 0.0, 2.0});
    fields.push_back({prefix + "Duration Fraction", &phase.durationFraction,
                      ConfigFieldType::Double, 0.0, 1.0});
    fields.push_back({prefix + "Edge Cutting Fraction",
                      &phase.edgeCuttingFraction, ConfigFieldType::Double,
                      0.0, 1.0});
    fields.push_back({prefix + "Density Grid Enabled",
                      &phase.densityGridEnabled, ConfigFieldType::Bool, 0.0,
                      1.0});
  }
}
