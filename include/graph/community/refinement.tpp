#pragma once

#include "graph/community/refinement.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <vector>

template <GraphLike G>
RefinementSystem<G>::RefinementSystem(DecoratedGraph<G> &dg, Configuration *config)
    : m_dg(&dg), m_config(RequireConfiguration(config)),
      m_community(dg.nodeSpace.template GetPool<CommunityComponent>()),
      m_size(dg.nodeSpace.template GetPool<NodeSizeComponent>()) {}

template <GraphLike G> void RefinementSystem<G>::Run(std::mt19937 &rng) {
  G &g = *m_dg->graph;
  uint32_t n = g.Size();
  if (n == 0)
    return;

  std::vector<double> size(n), deg(n);
  std::vector<uint32_t> group(n);
  for (uint32_t i = 0; i < n; i++) {
    size[i] = m_size->Find(i)->size;
    double d = 0.0;
    for (const AdjEntry &adj : g.OutNeighbors(g.MapToSparse(DenseNodeID(i))))
      d += g.GetWeight(adj.edge);
    deg[i] = d;
    group[i] = m_community->Find(i)->community.Raw();
  }

  double totalWeight = 0.0;
  for (EdgeID e : g.Edges())
    totalWeight += g.GetWeight(e);
  GainContext ctx{m_config->gamma, m_config->qualityFunction, totalWeight};

  std::unordered_map<uint32_t, std::vector<uint32_t>> groups;
  for (uint32_t i = 0; i < n; i++)
    groups[group[i]].push_back(i);

  std::vector<uint32_t> refined(n);
  for (uint32_t i = 0; i < n; i++)
    refined[i] = i;

  for (auto &[sLabel, members] : groups) {
    double sizeS = 0.0;
    for (uint32_t id : members)
      sizeS += size[id];

    std::unordered_set<uint32_t> memberSet(members.begin(), members.end());
    std::unordered_map<uint32_t, double> clusterSize, clusterDeg, clusterCut;
    std::unordered_map<uint32_t, uint32_t> ownerOf;

    // ownerOf must always be resolved to its current root (with path
    // compression) rather than read directly: a node's owner label can
    // itself have since merged elsewhere, and treating that stale label as
    // a live candidate can make two still-growing clusters merge into each
    // other, forming a cycle that the final root-chase below would spin on
    // forever.
    auto resolveRoot = [&](uint32_t x) {
      uint32_t r = x;
      while (ownerOf[r] != r)
        r = ownerOf[r];
      uint32_t cur = x;
      while (ownerOf[cur] != r) {
        uint32_t next = ownerOf[cur];
        ownerOf[cur] = r;
        cur = next;
      }
      return r;
    };

    for (uint32_t id : members) {
      ownerOf[id] = id;
      clusterSize[id] = size[id];
      clusterDeg[id] = deg[id];
      double cut = 0.0;
      for (const AdjEntry &adj : g.OutNeighbors(g.MapToSparse(DenseNodeID(id)))) {
        if (adj.other == g.MapToSparse(DenseNodeID(id)))
          continue;
        uint32_t oi = g.MapToDense(adj.other).Raw();
        if (!memberSet.contains(oi))
          continue;
        cut += g.GetWeight(adj.edge);
      }
      clusterCut[id] = cut;
    }

    std::vector<uint32_t> candidatesR;
    for (uint32_t id : members)
      if (IsWellConnected(clusterCut[id], clusterSize[id], sizeS, m_config->gamma))
        candidatesR.push_back(id);
    std::shuffle(candidatesR.begin(), candidatesR.end(), rng);

    for (uint32_t v : candidatesR) {
      if (ownerOf[v] != v)
        continue;

      std::unordered_map<uint32_t, double> weightTo;
      NodeID vSparse = g.MapToSparse(DenseNodeID(v));
      for (const AdjEntry &adj : g.OutNeighbors(vSparse)) {
        if (adj.other == vSparse)
          continue;
        uint32_t oi = g.MapToDense(adj.other).Raw();
        if (!memberSet.contains(oi))
          continue;
        uint32_t lbl = resolveRoot(oi);
        if (lbl == v)
          continue;
        weightTo[lbl] += g.GetWeight(adj.edge);
      }

      std::vector<std::pair<uint32_t, double>> options;
      for (const auto &[lbl, w] : weightTo) {
        if (!IsWellConnected(clusterCut[lbl], clusterSize[lbl], sizeS, m_config->gamma))
          continue;
        double gain = AddGain(ctx, w, clusterSize[lbl], clusterDeg[lbl], size[v], deg[v]);
        if (gain > m_config->minQualityGain)
          options.push_back({lbl, gain});
      }
      if (options.empty())
        continue;

      double maxGain = options[0].second;
      for (const auto &[lbl, gain] : options)
        maxGain = std::max(maxGain, gain);

      double theta = std::max(m_config->theta, 1e-6);
      std::vector<double> weights;
      weights.reserve(options.size());
      double sumW = 0.0;
      for (const auto &[lbl, gain] : options) {
        double w = std::exp((gain - maxGain) / theta);
        weights.push_back(w);
        sumW += w;
      }

      std::uniform_real_distribution<double> dist(0.0, sumW);
      double r = dist(rng);
      uint32_t chosen = options.back().first;
      double acc = 0.0;
      for (size_t i = 0; i < options.size(); i++) {
        acc += weights[i];
        if (r <= acc) {
          chosen = options[i].first;
          break;
        }
      }

      double wToChosen = weightTo[chosen];
      clusterCut[chosen] = clusterCut[chosen] + clusterCut[v] - 2.0 * wToChosen;
      clusterSize[chosen] += clusterSize[v];
      clusterDeg[chosen] += clusterDeg[v];
      ownerOf[v] = chosen;
    }

    for (uint32_t id : members)
      refined[id] = resolveRoot(id);
  }

  for (uint32_t i = 0; i < n; i++)
    m_community->Find(i)->community = CommunityID(refined[i]);
}
