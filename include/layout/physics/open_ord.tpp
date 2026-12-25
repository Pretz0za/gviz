#pragma once

#include "concept/graphLike.hpp"
#include "ds/vector.hpp"
#include "ecs/exceptions.hpp"
#include "graph/components/adjacency.hpp"
#include "graph/types.hpp"
#include "layout/physics/open_ord.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

template <GraphLike G>
OpenOrdPhysicsSystem<G>::OpenOrdPhysicsSystem(DecoratedGraph<View> &dg,
                                              DensityGridSystem<View> *density,
                                              Configuration *config)
    : m_config(RequireConfiguration(config)), m_view(dg.graph),
      m_density(density),
      m_positions(dg.template GetNodePool<PositionComponent>()),
      m_radius(dg.template GetNodePool<RadiusComponent>()),
      m_dimension(dg.dimension), m_rng(m_config->randomSeed) {
  if (m_positions == nullptr)
    throw MissingResourceException<PositionComponent>();
  if (m_radius == nullptr)
    m_radius = dg.template SetNodePool<RadiusComponent>();
}

template <GraphLike G>
void OpenOrdPhysicsSystem<G>::randomJump(const double *origin,
                                         double temperature, double *out,
                                         std::mt19937 &rng) {
  Copy(origin, out, m_dimension);
  if (temperature <= 0.0)
    return;

  std::normal_distribution<double> gauss(0.0, 1.0);
  double dir[m_dimension];
  double norm;
  do {
    for (uint8_t d = 0; d < m_dimension; d++)
      dir[d] = gauss(rng);
    norm = L2Norm(dir, m_dimension);
  } while (norm < 1e-9);

  std::uniform_real_distribution<double> unif(0.0, 1.0);
  double radius = temperature * unif(rng);
  Vecaxpy(radius / norm, dir, out, m_dimension);
}

template <GraphLike G>
double OpenOrdPhysicsSystem<G>::energy(const double *candidate,
                                       const std::vector<NeighborInfo> &active,
                                       const AnnealingPhase &phase) const {
  double attractive = 0.0;
  for (const NeighborInfo &n : active) {
    double d = Distance(candidate, n.pos, m_dimension);
    attractive += n.weight * d * d;
  }
  attractive *= phase.attraction;

  double density = 0.0;
  if (phase.densityGridEnabled && m_density != nullptr)
    density = m_density->DensityAt(candidate);

  return attractive + density;
}

template <GraphLike G>
void OpenOrdPhysicsSystem<G>::UpdateNode(DenseNodeID v,
                                         const AnnealingPhase &phase,
                                         double maxPairwiseDistance,
                                         const double *snapshot,
                                         uint32_t iterationIndex) {
  PositionComponent *vPos = m_positions->Find(v.Raw());
  const double *vSrc = snapshot != nullptr
                           ? snapshot + static_cast<size_t>(v.Raw()) * m_dimension
                           : vPos->pos;
  double currPos[m_dimension];
  Copy(vSrc, currPos, m_dimension);

  NodeID sparse = m_view->MapToSparse(v);
  // Reused per-thread buffers rather than fresh vectors per call: UpdateNode
  // runs once per node per iteration, frequently in parallel across workers,
  // so a fresh heap allocation here on every single call multiplies into a
  // very large number of concurrent small malloc/free cycles.
  thread_local std::vector<NeighborInfo> neighbors;
  neighbors.clear();
  size_t closestIdx = 0;
  double closestDist = std::numeric_limits<double>::infinity();

  for (AdjEntry adj : m_view->OutNeighbors(sparse)) {
    DenseNodeID u = m_view->MapToDense(adj.other);
    if (u == v)
      continue;
    // Reading from the start-of-round snapshot (instead of the live pool)
    // is what makes this Jacobi-style rather than Gauss-Seidel: every
    // worker sees every other node exactly as it was before this round
    // started, never a neighbor another worker has already moved this
    // round, matching the paper's own parallel update (section 3.2).
    const double *uSrc = snapshot != nullptr
                             ? snapshot + static_cast<size_t>(u.Raw()) * m_dimension
                             : m_positions->Find(u.Raw())->pos;
    double d = Distance(currPos, uSrc, m_dimension);
    if (m_config->radiusAwareDistance)
      d -= m_radius->Find(v.Raw())->radius + m_radius->Find(u.Raw())->radius;
    double w = static_cast<double>(m_view->GetWeight(adj.edge));
    neighbors.push_back({uSrc, w, d});
    if (d < closestDist) {
      closestDist = d;
      closestIdx = neighbors.size() - 1;
    }
  }

  thread_local std::vector<NeighborInfo> active;
  active.clear();
  if (phase.edgeCuttingFraction > 0.0 && !neighbors.empty()) {
    double threshold = maxPairwiseDistance * (1.0 - phase.edgeCuttingFraction);
    active.reserve(neighbors.size());
    for (const NeighborInfo &n : neighbors)
      if (n.dist <= threshold)
        active.push_back(n);
    if (active.empty())
      active.push_back(neighbors[closestIdx]);
  } else {
    active = neighbors;
  }

  double centroid[m_dimension];
  ZeroOut(centroid, m_dimension);
  double totalWeight = 0.0;
  for (const NeighborInfo &n : active) {
    Vecaxpy(n.weight, n.pos, centroid, m_dimension);
    totalWeight += n.weight;
  }
  if (totalWeight > 0.0)
    Scale(centroid, 1.0 / totalWeight, m_dimension);
  else
    Copy(currPos, centroid, m_dimension);

  double barrierCandidate[m_dimension];
  Copy(currPos, barrierCandidate, m_dimension);
  double delta[m_dimension];
  Subtract(centroid, currPos, delta, m_dimension);
  Scale(delta, phase.damping, m_dimension);
  Vecaxpy(1.0, delta, barrierCandidate, m_dimension);

  double randomCandidate[m_dimension];
  if (snapshot != nullptr) {
    uint32_t seed = m_config->randomSeed ^ (v.Raw() * 2246822519u) ^
                    (iterationIndex * 3266489917u);
    std::mt19937 localRng(seed);
    randomJump(currPos, phase.temperature, randomCandidate, localRng);
  } else {
    randomJump(currPos, phase.temperature, randomCandidate, m_rng);
  }

  double energyRandom = energy(randomCandidate, active, phase);
  double energyBarrier = energy(barrierCandidate, active, phase);

  const double *chosen =
      (energyRandom <= energyBarrier) ? randomCandidate : barrierCandidate;
  Copy(chosen, vPos->pos, m_dimension);
}

template <GraphLike G>
double OpenOrdPhysicsSystem<G>::MaxPairwiseDistance(ThreadPool *pool) const {
  auto &data = m_positions->Data();
  size_t n = data.Size();
  if (n == 0)
    return 0.0;

  double lo[m_dimension], hi[m_dimension];
  for (uint8_t d = 0; d < m_dimension; d++) {
    lo[d] = data[0].pos[d];
    hi[d] = data[0].pos[d];
  }

  if (pool == nullptr || pool->ThreadCount() <= 1 || n < 2 * pool->ThreadCount()) {
    for (const auto &p : data) {
      for (uint8_t d = 0; d < m_dimension; d++) {
        lo[d] = std::fmin(lo[d], p.pos[d]);
        hi[d] = std::fmax(hi[d], p.pos[d]);
      }
    }
    return Distance(lo, hi, m_dimension);
  }

  size_t workerCount = pool->ThreadCount();
  std::vector<double> localLo(workerCount * m_dimension);
  std::vector<double> localHi(workerCount * m_dimension);
  for (size_t w = 0; w < workerCount; w++) {
    for (uint8_t d = 0; d < m_dimension; d++) {
      localLo[w * m_dimension + d] = data[0].pos[d];
      localHi[w * m_dimension + d] = data[0].pos[d];
    }
  }

  size_t chunk = (n + workerCount - 1) / workerCount;
  pool->ParallelFor(workerCount, [&](size_t w) {
    size_t begin = w * chunk;
    size_t end = std::min(n, begin + chunk);
    double *myLo = &localLo[w * m_dimension];
    double *myHi = &localHi[w * m_dimension];
    for (size_t i = begin; i < end; i++) {
      for (uint8_t d = 0; d < m_dimension; d++) {
        myLo[d] = std::fmin(myLo[d], data[i].pos[d]);
        myHi[d] = std::fmax(myHi[d], data[i].pos[d]);
      }
    }
  });

  for (size_t w = 0; w < workerCount; w++) {
    for (uint8_t d = 0; d < m_dimension; d++) {
      lo[d] = std::fmin(lo[d], localLo[w * m_dimension + d]);
      hi[d] = std::fmax(hi[d], localHi[w * m_dimension + d]);
    }
  }
  return Distance(lo, hi, m_dimension);
}
