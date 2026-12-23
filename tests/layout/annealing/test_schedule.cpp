// AnnealingSchedule distributes a fixed iteration budget across a 5-phase
// AnnealingPhaseSet proportional to each phase's durationFraction, and
// silently skips over phases whose share rounds down to zero -- this is how
// the multilevel refinement schedules "skip liquid"/"drop simmer" purely
// from data (see DefaultRefinementPhases in phase.hpp).

#include "catch_amalgamated.hpp"
#include "layout/annealing/schedule.hpp"

#include <set>

TEST_CASE("Default phase set visits all five phases across a full run",
         "[layout][annealing][schedule]") {
  AnnealingSchedule schedule;
  schedule.Begin(DefaultAnnealingPhases(), 500);

  std::set<uint8_t> visited;
  visited.insert(schedule.CurrentPhaseIndex());
  while (!schedule.Done()) {
    schedule.Tick();
    visited.insert(schedule.CurrentPhaseIndex());
  }

  REQUIRE(visited == std::set<uint8_t>{0, 1, 2, 3, 4});
}

TEST_CASE("Schedule stops exactly at the requested iteration count",
         "[layout][annealing][schedule]") {
  AnnealingSchedule schedule;
  schedule.Begin(DefaultAnnealingPhases(), 100);

  uint32_t ticks = 0;
  while (!schedule.Done()) {
    schedule.Tick();
    ticks++;
  }

  REQUIRE(ticks == 100);
  REQUIRE(schedule.IterationsElapsed() == 100);
}

TEST_CASE("Refinement phase set never visits liquid or simmer",
         "[layout][annealing][schedule]") {
  AnnealingSchedule schedule;
  schedule.Begin(DefaultRefinementPhases(), 200);

  std::set<uint8_t> visited;
  visited.insert(schedule.CurrentPhaseIndex());
  while (!schedule.Done()) {
    schedule.Tick();
    visited.insert(schedule.CurrentPhaseIndex());
  }

  REQUIRE(visited.count(0) == 0); // liquid
  REQUIRE(visited.count(4) == 0); // simmer
}

TEST_CASE("Final level phase set keeps simmer and uses aggressive cutting",
         "[layout][annealing][schedule]") {
  AnnealingPhaseSet phases = DefaultFinalLevelPhases();
  REQUIRE(phases[4].durationFraction > 0.0);
  REQUIRE(phases[1].edgeCuttingFraction == Catch::Approx(1.0));
  REQUIRE(phases[2].edgeCuttingFraction == Catch::Approx(1.0));
}

TEST_CASE("MaxEdgeCuttingPhases forces every cutting-enabled phase to 1.0",
         "[layout][annealing][schedule]") {
  AnnealingPhaseSet phases = MaxEdgeCuttingPhases(DefaultAnnealingPhases());
  for (const AnnealingPhase &phase : phases) {
    if (phase.edgeCuttingFraction > 0.0)
      REQUIRE(phase.edgeCuttingFraction == Catch::Approx(1.0));
  }
  // Phases that never cut (e.g. liquid) stay untouched.
  REQUIRE(phases[0].edgeCuttingFraction == Catch::Approx(0.0));
}
