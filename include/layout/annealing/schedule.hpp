#pragma once

#include "layout/annealing/phase.hpp"
#include <algorithm>
#include <array>
#include <cstdint>

// Walks a fixed AnnealingPhaseSet by elapsed-iteration fraction: Begin()
// snapshots the phases and distributes totalIterations across them
// proportional to durationFraction, then each Tick() advances one iteration,
// skipping over any phase whose share rounds down to zero (how liquid/
// simmer get "skipped"/"dropped" for multilevel refinement passes, purely
// from data rather than special-cased control flow).
class AnnealingSchedule {
public:
  AnnealingSchedule() = default;

  void Begin(const AnnealingPhaseSet &phases, uint32_t totalIterations) {
    m_phases = phases;
    m_totalIterations = totalIterations;
    m_elapsed = 0;
    m_phaseIndex = 0;
    m_phaseElapsed = 0;

    uint32_t assigned = 0;
    for (uint8_t i = 0; i + 1 < kAnnealingPhaseCount; i++) {
      uint32_t count = static_cast<uint32_t>(
          phases[i].durationFraction * static_cast<double>(totalIterations));
      count = std::min(count, totalIterations - assigned);
      m_phaseIterations[i] = count;
      assigned += count;
    }
    m_phaseIterations[kAnnealingPhaseCount - 1] = totalIterations - assigned;

    advanceWhileEmpty();
  }

  void Tick() {
    if (Done())
      return;
    m_elapsed++;
    m_phaseElapsed++;
    // Skipping this once Done() means the schedule never advances into a
    // trailing zero-duration phase (e.g. simmer dropped during multilevel
    // refinement) on the final tick -- CurrentPhaseIndex() keeps reporting
    // whichever phase actually did the last unit of work.
    if (!Done())
      advanceWhileEmpty();
  }

  bool Done() const { return m_elapsed >= m_totalIterations; }

  const AnnealingPhase &Current() const { return m_phases[m_phaseIndex]; }

  uint8_t CurrentPhaseIndex() const { return m_phaseIndex; }
  uint32_t TotalIterations() const { return m_totalIterations; }
  uint32_t IterationsElapsed() const { return m_elapsed; }

private:
  void advanceWhileEmpty() {
    while (m_phaseIndex + 1 < kAnnealingPhaseCount &&
          m_phaseElapsed >= m_phaseIterations[m_phaseIndex]) {
      m_phaseIndex++;
      m_phaseElapsed = 0;
    }
  }

  AnnealingPhaseSet m_phases{};
  std::array<uint32_t, kAnnealingPhaseCount> m_phaseIterations{};
  uint32_t m_totalIterations = 0;
  uint32_t m_elapsed = 0;
  uint8_t m_phaseIndex = 0;
  uint32_t m_phaseElapsed = 0;
};
