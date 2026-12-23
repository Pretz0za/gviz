#pragma once

#include "graph/community/local_moving.hpp"
#include <algorithm>
#include <deque>
#include <unordered_map>
#include <vector>

template <GraphLike G>
LocalMovingSystem<G>::LocalMovingSystem(DecoratedGraph<G> &dg, Configuration *config)
    : m_dg(&dg), m_config(RequireConfiguration(config)),
      m_community(dg.nodeSpace.template GetPool<CommunityComponent>()),
      m_size(dg.nodeSpace.template GetPool<NodeSizeComponent>()) {}

template <GraphLike G>
double LocalMovingSystem<G>::weightedDegree(DenseNodeID v) const {
  double total = 0.0;
  for (const AdjEntry &adj : m_dg->graph->OutNeighbors(m_dg->graph->MapToSparse(v)))
    total += m_dg->graph->GetWeight(adj.edge);
  return total;
}

template <GraphLike G> bool LocalMovingSystem<G>::Run(std::mt19937 &rng) {
  G &g = *m_dg->graph;
  uint32_t n = g.Size();
  if (n == 0)
    return true;

  std::vector<double> size(n), deg(n);
  std::vector<uint32_t> community(n);
  for (uint32_t i = 0; i < n; i++) {
    size[i] = m_size->Find(i)->size;
    deg[i] = weightedDegree(DenseNodeID(i));
    community[i] = m_community->Find(i)->community.Raw();
  }

  double totalWeight = 0.0;
  for (EdgeID e : g.Edges())
    totalWeight += g.GetWeight(e);
  GainContext ctx{m_config->gamma, m_config->qualityFunction, totalWeight};

  std::unordered_map<uint32_t, double> commSize, commDeg;
  for (uint32_t i = 0; i < n; i++) {
    commSize[community[i]] += size[i];
    commDeg[community[i]] += deg[i];
  }

  std::vector<NodeID> order;
  order.reserve(n);
  for (NodeID id : g.Nodes())
    order.push_back(id);
  std::shuffle(order.begin(), order.end(), rng);

  std::deque<NodeID> queue(order.begin(), order.end());
  std::vector<bool> inQueue(n, true);

  uint32_t nextLabel = n;
  uint64_t cap = static_cast<uint64_t>(n) * std::max<uint32_t>(1, m_config->maxIterations);
  uint64_t popCount = 0;
  bool converged = true;

  while (!queue.empty()) {
    if (++popCount > cap) {
      converged = false;
      break;
    }

    NodeID v = queue.front();
    queue.pop_front();
    DenseNodeID dv = g.MapToDense(v);
    uint32_t vi = dv.Raw();
    inQueue[vi] = false;

    uint32_t curLabel = community[vi];
    commSize[curLabel] -= size[vi];
    commDeg[curLabel] -= deg[vi];

    std::unordered_map<uint32_t, double> weightTo;
    for (const AdjEntry &adj : g.OutNeighbors(v)) {
      if (adj.other == v)
        continue;
      uint32_t oi = g.MapToDense(adj.other).Raw();
      weightTo[community[oi]] += g.GetWeight(adj.edge);
    }

    double weightToOld = weightTo.count(curLabel) ? weightTo[curLabel] : 0.0;
    double removalGain = RemovalGain(ctx, weightToOld, commSize[curLabel],
                                     commDeg[curLabel], size[vi], deg[vi]);

    double bestGain = 0.0;
    uint32_t bestLabel = curLabel;
    for (const auto &[label, w] : weightTo) {
      if (label == curLabel)
        continue;
      double gain = removalGain + AddGain(ctx, w, commSize[label], commDeg[label], size[vi], deg[vi]);
      if (gain > bestGain + m_config->minQualityGain) {
        bestGain = gain;
        bestLabel = label;
      }
    }

    bool trySingleton = commSize[curLabel] > 1e-12;
    if (trySingleton && removalGain > bestGain + m_config->minQualityGain) {
      bestGain = removalGain;
      bestLabel = nextLabel;
    }

    if (bestLabel == curLabel) {
      commSize[curLabel] += size[vi];
      commDeg[curLabel] += deg[vi];
      continue;
    }

    uint32_t finalLabel = (bestLabel == nextLabel) ? nextLabel++ : bestLabel;
    commSize[finalLabel] += size[vi];
    commDeg[finalLabel] += deg[vi];
    community[vi] = finalLabel;

    for (const AdjEntry &adj : g.OutNeighbors(v)) {
      if (adj.other == v)
        continue;
      uint32_t oi = g.MapToDense(adj.other).Raw();
      if (!inQueue[oi]) {
        inQueue[oi] = true;
        queue.push_back(adj.other);
      }
    }
  }

  for (uint32_t i = 0; i < n; i++)
    m_community->Find(i)->community = CommunityID(community[i]);

  return converged;
}
