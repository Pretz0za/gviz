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
      m_distanceCalc(dg),
      m_dimension(dg.dimension), m_rng(m_config->randomSeed) {
  if (m_positions == nullptr)
    throw MissingResourceException<PositionComponent>();
}

template <GraphLike G>
void OpenOrdPhysicsSystem<G>::randomJump(const double *origin,
                                         double temperature, double *out) {
  Copy(origin, out, m_dimension);
  if (temperature <= 0.0)
    return;

  std::normal_distribution<double> gauss(0.0, 1.0);
  double dir[m_dimension];
  double norm;
  do {
    for (uint8_t d = 0; d < m_dimension; d++)
      dir[d] = gauss(m_rng);
    norm = L2Norm(dir, m_dimension);
  } while (norm < 1e-9);

  std::uniform_real_distribution<double> unif(0.0, 1.0);
  double radius = temperature * unif(m_rng);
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
                                         double maxPairwiseDistance) {
  PositionComponent *vPos = m_positions->Find(v.Raw());
  double currPos[m_dimension];
  Copy(vPos->pos, currPos, m_dimension);

  NodeID sparse = m_view->MapToSparse(v);
  std::vector<NeighborInfo> neighbors;
  size_t closestIdx = 0;
  double closestDist = std::numeric_limits<double>::infinity();

  for (AdjEntry adj : m_view->OutNeighbors(sparse)) {
    DenseNodeID u = m_view->MapToDense(adj.other);
    if (u == v)
      continue;
    const PositionComponent *uPos = m_positions->Find(u.Raw());
    double d = m_distanceCalc.BetweenNodes(v, u);
    double w = static_cast<double>(m_view->GetWeight(adj.edge));
    neighbors.push_back({uPos->pos, w, d});
    if (d < closestDist) {
      closestDist = d;
      closestIdx = neighbors.size() - 1;
    }
  }

  std::vector<NeighborInfo> active;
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
  randomJump(currPos, phase.temperature, randomCandidate);

  double energyRandom = energy(randomCandidate, active, phase);
  double energyBarrier = energy(barrierCandidate, active, phase);

  const double *chosen =
      (energyRandom <= energyBarrier) ? randomCandidate : barrierCandidate;
  Copy(chosen, vPos->pos, m_dimension);
}

template <GraphLike G>
double OpenOrdPhysicsSystem<G>::MaxPairwiseDistance() const {
  auto &data = m_positions->Data();
  if (data.Size() == 0)
    return 0.0;

  double lo[m_dimension], hi[m_dimension];
  for (uint8_t d = 0; d < m_dimension; d++) {
    lo[d] = data[0].pos[d];
    hi[d] = data[0].pos[d];
  }
  for (const auto &p : data) {
    for (uint8_t d = 0; d < m_dimension; d++) {
      lo[d] = std::fmin(lo[d], p.pos[d]);
      hi[d] = std::fmax(hi[d], p.pos[d]);
    }
  }
  return Distance(lo, hi, m_dimension);
}
