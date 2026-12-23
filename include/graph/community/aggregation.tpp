#pragma once

#include "graph/community/aggregation.hpp"
#include <map>
#include <unordered_map>
#include <utility>

template <GraphLike G>
AggregationSystem<G>::AggregationSystem(DecoratedGraph<G> &dg) : m_dg(&dg) {}

template <GraphLike G> typename AggregationSystem<G>::Result AggregationSystem<G>::Build() {
  G &g = *m_dg->graph;
  uint32_t n = g.Size();

  auto *community = m_dg->nodeSpace.template GetPool<CommunityComponent>();
  auto *size = m_dg->nodeSpace.template GetPool<NodeSizeComponent>();

  std::unordered_map<uint32_t, uint32_t> labelToNewId;
  std::vector<DenseNodeID> nodeToAggregate(n);
  for (uint32_t i = 0; i < n; i++) {
    uint32_t label = community->Find(i)->community.Raw();
    auto it = labelToNewId.find(label);
    uint32_t newId;
    if (it == labelToNewId.end()) {
      newId = static_cast<uint32_t>(labelToNewId.size());
      labelToNewId.emplace(label, newId);
    } else {
      newId = it->second;
    }
    nodeToAggregate[i] = DenseNodeID(newId);
  }

  uint32_t k = static_cast<uint32_t>(labelToNewId.size());
  std::vector<double> aggregateSizes(k, 0.0);
  for (uint32_t i = 0; i < n; i++)
    aggregateSizes[nodeToAggregate[i].Raw()] += size->Find(i)->size;

  std::vector<double> selfLoopWeight(k, 0.0);
  std::map<std::pair<uint32_t, uint32_t>, double> interWeight;

  for (EdgeID e : g.Edges()) {
    EdgeComponent ec = g.GetEdge(e);
    uint32_t a = nodeToAggregate[g.MapToDense(ec.from).Raw()].Raw();
    uint32_t b = nodeToAggregate[g.MapToDense(ec.to).Raw()].Raw();
    double w = g.GetWeight(e);
    if (a == b) {
      selfLoopWeight[a] += w;
    } else {
      auto key = a < b ? std::make_pair(a, b) : std::make_pair(b, a);
      interWeight[key] += w;
    }
  }

  Graph aggregate;
  for (uint32_t i = 0; i < k; i++)
    aggregate.AddNode();

  for (uint32_t c = 0; c < k; c++)
    if (selfLoopWeight[c] > 0.0)
      aggregate.AddEdge(NodeID(c), NodeID(c), static_cast<float>(selfLoopWeight[c]));

  for (const auto &[key, w] : interWeight)
    aggregate.AddEdge(NodeID(key.first), NodeID(key.second), static_cast<float>(w));

  return Result{std::move(aggregate), std::move(nodeToAggregate), std::move(aggregateSizes)};
}
