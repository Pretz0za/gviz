#pragma once

#include "graph/community/leiden.hpp"
#include <unordered_set>

template <GraphLike G>
LeidenCommunityDetector<G>::LeidenCommunityDetector(G &graph, Configuration *config)
    : m_config(RequireConfiguration(config)), m_view(&graph), m_dg(m_view),
      m_rng(m_config->seed) {

  m_dg.nodeSpace.template SetPool<CommunityComponent>();

  Graph g0 = copyOriginalGraph();
  uint32_t n = g0.Size();
  m_workingGraph = std::make_unique<Graph>(std::move(g0));
  m_workingDg = std::make_unique<DecoratedGraph<Graph>>(*m_workingGraph);

  auto *commPool = m_workingDg->nodeSpace.template SetPool<CommunityComponent>();
  m_workingDg->nodeSpace.template SetPool<NodeSizeComponent>();
  for (uint32_t i = 0; i < n; i++)
    commPool->Find(i)->community = CommunityID(i);
}

template <GraphLike G> Graph LeidenCommunityDetector<G>::copyOriginalGraph() const {
  Graph g;
  uint32_t n = m_view.Size();
  for (uint32_t i = 0; i < n; i++)
    g.AddNode();

  for (EdgeID e : m_view.Edges()) {
    EdgeComponent ec = m_view.GetEdge(e);
    uint32_t a = m_view.MapToDense(ec.from).Raw();
    uint32_t b = m_view.MapToDense(ec.to).Raw();
    g.AddEdge(NodeID(a), NodeID(b), m_view.GetWeight(e));
  }
  return g;
}

template <GraphLike G> bool LeidenCommunityDetector<G>::stepOneLevel() {
  m_config->localMoving.gamma = m_config->gamma;
  m_config->localMoving.qualityFunction = m_config->qualityFunction;
  m_config->localMoving.minQualityGain = m_config->convergenceTolerance;
  m_config->refinement.gamma = m_config->gamma;
  m_config->refinement.theta = m_config->theta;
  m_config->refinement.qualityFunction = m_config->qualityFunction;
  m_config->refinement.minQualityGain = m_config->convergenceTolerance;

  LocalMovingSystem<Graph> localMoving(*m_workingDg, &m_config->localMoving);
  localMoving.Run(m_rng);

  uint32_t n = m_workingGraph->Size();
  auto *commPool = m_workingDg->nodeSpace.template GetPool<CommunityComponent>();
  std::vector<CommunityID> localMovingPartition(n);
  for (uint32_t i = 0; i < n; i++)
    localMovingPartition[i] = commPool->Find(i)->community;

  RefinementSystem<Graph> refinement(*m_workingDg, &m_config->refinement);
  refinement.Run(m_rng);

  AggregationSystem<Graph> aggregation(*m_workingDg);
  typename AggregationSystem<Graph>::Result result = aggregation.Build();

  m_levelMaps.push_back(result.nodeToAggregate);
  m_levelCount++;

  bool noProgress = result.graph.Size() >= n;
  bool capped = m_levelCount >= m_config->maxLevels;
  if (noProgress || capped) {
    m_hitMaxLevels = !noProgress && capped;
    m_finalPartition = std::move(localMovingPartition);
    finalize();
    m_done = true;
    return false;
  }

  uint32_t newN = result.graph.Size();
  std::vector<CommunityID> seed(newN);
  std::vector<bool> seeded(newN, false);
  for (uint32_t oldId = 0; oldId < n; oldId++) {
    uint32_t newId = result.nodeToAggregate[oldId].Raw();
    if (!seeded[newId]) {
      seed[newId] = localMovingPartition[oldId];
      seeded[newId] = true;
    }
  }

  m_workingGraph = std::make_unique<Graph>(std::move(result.graph));
  m_workingDg = std::make_unique<DecoratedGraph<Graph>>(*m_workingGraph);
  auto *newCommPool = m_workingDg->nodeSpace.template SetPool<CommunityComponent>();
  auto *newSizePool = m_workingDg->nodeSpace.template SetPool<NodeSizeComponent>();
  for (uint32_t i = 0; i < newN; i++) {
    newCommPool->Find(i)->community = seed[i];
    newSizePool->Find(i)->size = result.aggregateSizes[i];
  }

  return true;
}

template <GraphLike G> void LeidenCommunityDetector<G>::finalize() {
  uint32_t n0 = m_dg.graph->Size();
  auto *commPool = m_dg.nodeSpace.template GetPool<CommunityComponent>();

  std::unordered_set<uint32_t> distinct;
  for (uint32_t i = 0; i < n0; i++) {
    uint32_t cur = i;
    for (const auto &map : m_levelMaps)
      cur = map[cur].Raw();
    CommunityID final = m_finalPartition[cur];
    commPool->Find(i)->community = final;
    distinct.insert(final.Raw());
  }

  m_dg.template SetResource<CommunityDetectionResource>(CommunityDetectionResource{
      m_levelCount, !m_hitMaxLevels, static_cast<uint32_t>(distinct.size())});
}

template <GraphLike G> void LeidenCommunityDetector<G>::Tick() {
  if (m_done)
    return;
  stepOneLevel();
}

template <GraphLike G> void LeidenCommunityDetector<G>::Run() {
  while (!Done())
    Tick();
}
