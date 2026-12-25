#pragma once

#include "concept/graphLike.hpp"
#include "ds/vector.hpp"
#include "graph/components/adjacency.hpp"
#include "graph/components/edge.hpp"
#include "graph/types.hpp"
#include "layout/algorithms/open_ord.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_set>

template <GraphLike G>
OpenOrdLayoutAlgorithm<G>::OpenOrdLayoutAlgorithm(G &graph,
                                                  Configuration *config)
    : m_config(RequireConfiguration(config)), m_dimension(m_config->dimension),
      m_graph(&graph),
      m_pool(m_config->threadCount == 0 ? ThreadPool::DefaultThreadCount()
                                        : m_config->threadCount) {}

template <GraphLike G> void OpenOrdLayoutAlgorithm<G>::RunCoarsening() {
  m_levels.clear();
  m_state.reset();

  View view(m_graph);
  auto level0 = std::make_unique<OpenOrdLevel>(ToPlainGraph(view));
  m_levels.push_back(std::move(level0));

  AverageLinkClustering clustering(&m_config->clusteringConfig);

  while (m_levels.back()->graph.Size() > m_config->minGraphSize &&
         static_cast<uint32_t>(m_levels.size() - 1) < m_config->maxLevels &&
         m_levels.back()->graph.EdgeCount() > 0) {
    OpenOrdLevel &currentLevel = *m_levels.back();
    Graph &current = currentLevel.graph;

    std::vector<double> positions = runClusteringLayout(current);
    std::vector<ClusterCandidateEdge> candidateEdges =
        buildCandidateEdges(current, positions);
    if (candidateEdges.empty())
      break;

    // Cluster() should return just the cluster size. it should take in a
    // decorated graph and store clusterOf as a DenseComponentPool
    ClusterResult clusterResult = clustering.Cluster(
        current.Size(), positions.data(), m_dimension, candidateEdges);

    if (clusterResult.clusterCount == 0 ||
        clusterResult.clusterCount >= current.Size())
      break;

    // CoarsendGraph() should create and return an OpenOrdLevel(dg + g), and
    // store parentOf in the decorated graph itself, instead of another array
    // thats copied back. Alternatively, the caller can be responsible for
    // creating a DecoratedGraph and passing it in
    CoarsenResult coarsened = CoarsenGraph(current, clusterResult.clusterOf,
                                           clusterResult.clusterCount);

    auto *parentPool =
        currentLevel.decorated.SetNodePool<ParentComponent>();
    for (uint32_t i = 0; i < coarsened.parentOf.size(); i++)
      parentPool->Find(i)->parent = coarsened.parentOf[i];

    auto nextLevel =
        std::make_unique<OpenOrdLevel>(std::move(coarsened.coarse));
    m_levels.push_back(std::move(nextLevel));
  }

  m_levelCount = static_cast<uint32_t>(m_levels.size());
  m_currentLevel = m_levelCount;
}

template <GraphLike G>
std::vector<double> OpenOrdLayoutAlgorithm<G>::runClusteringLayout(Graph &g) {
  OpenOrdLevelState<Graph> state(g, m_dimension, &m_config->densityConfig,
                                 &m_config->physicsConfig,
                                 m_config->setupRadiusPool);
  auto &positions = state.Positions()->Data();
  for (auto &p : positions)
    ZeroOut(p.pos, m_dimension);

  AnnealingPhaseSet maxCutPhases =
      MaxEdgeCuttingPhases(m_config->defaultPhases);
  state.Schedule().Begin(maxCutPhases, m_config->coarseningIterations);

  while (!state.Schedule().Done()) {
    parallelTick(state, state.Schedule().Current());
    state.Schedule().Tick();
  }

  return state.Positions()->TakeStorage();
}

template <GraphLike G>
std::vector<ClusterCandidateEdge>
OpenOrdLayoutAlgorithm<G>::buildCandidateEdges(
    Graph &g, const std::vector<double> &positions) const {
  std::vector<ClusterCandidateEdge> edges;
  uint32_t n = g.Size();
  if (n == 0)
    return edges;

  double lo[m_dimension], hi[m_dimension];
  for (uint8_t d = 0; d < m_dimension; d++) {
    lo[d] = positions[d];
    hi[d] = positions[d];
  }
  for (uint32_t i = 0; i < n; i++) {
    for (uint8_t d = 0; d < m_dimension; d++) {
      double val = positions[static_cast<size_t>(i) * m_dimension + d];
      lo[d] = std::fmin(lo[d], val);
      hi[d] = std::fmax(hi[d], val);
    }
  }
  double maxDist = Distance(lo, hi, m_dimension);
  // Approximates "edges not cut by the layout algorithm" (section 3.4) by
  // re-applying the default (non-aggressive) cutting threshold to the
  // converged max-edge-cutting drawing: edges shorter than that threshold
  // are the ones ordinary cutting would still keep.
  double threshold =
      maxDist * (1.0 - m_config->defaultPhases[1].edgeCuttingFraction);

  std::unordered_set<uint64_t> added;
  auto addEdge = [&](uint32_t a, uint32_t b) {
    if (a == b)
      return;
    uint32_t loId = std::min(a, b), hiId = std::max(a, b);
    uint64_t key = (static_cast<uint64_t>(loId) << 32) | hiId;
    if (added.insert(key).second)
      edges.push_back(
          {loId, hiId,
           Distance(&positions[static_cast<size_t>(a) * m_dimension],
                    &positions[static_cast<size_t>(b) * m_dimension],
                    m_dimension)});
  };

  for (uint32_t u = 0; u < n; u++) {
    NodeID uid{u};
    double bestWeight = -1.0;
    uint32_t bestWeightNbr = u;
    double bestDist = std::numeric_limits<double>::infinity();
    uint32_t nearestNbr = u;
    bool hasNbr = false;

    for (AdjEntry adj : g.OutNeighbors(uid)) {
      uint32_t v = adj.other.Raw();
      hasNbr = true;
      double d = Distance(&positions[static_cast<size_t>(u) * m_dimension],
                          &positions[static_cast<size_t>(v) * m_dimension],
                          m_dimension);
      if (d < bestDist) {
        bestDist = d;
        nearestNbr = v;
      }
      double w = g.GetWeight(adj.edge);
      if (w > bestWeight) {
        bestWeight = w;
        bestWeightNbr = v;
      }
      if (d <= threshold)
        addEdge(u, v);
    }

    if (hasNbr) {
      addEdge(u, nearestNbr);
      addEdge(u, bestWeightNbr);
    }
  }

  return edges;
}

template <GraphLike G>
const AnnealingPhaseSet &
OpenOrdLayoutAlgorithm<G>::selectPhases(uint32_t level) const {
  if (level == m_levelCount - 1)
    return m_config->defaultPhases;
  if (level == 0)
    return m_config->finalPhases;
  return m_config->refinementPhases;
}

template <GraphLike G> void OpenOrdLayoutAlgorithm<G>::BeginLevel() {
  if (m_levelCount == 0)
    throw std::runtime_error(
        "OpenOrdLayoutAlgorithm::BeginLevel called before RunCoarsening");

  bool first = (m_state == nullptr);
  std::vector<double> parentPositions;

  if (first) {
    m_currentLevel = m_levelCount - 1;
  } else {
    parentPositions = m_state->Positions()->TakeStorage();
  }

  m_state = std::make_unique<OpenOrdLevelState<Graph>>(
      m_levels[m_currentLevel]->graph, m_dimension, &m_config->densityConfig,
      &m_config->physicsConfig, m_config->setupRadiusPool);

  auto &positions = m_state->Positions()->Data();
  if (first) {
    for (auto &p : positions)
      ZeroOut(p.pos, m_dimension);
  } else {
    auto *parentPool = m_levels[m_currentLevel]
                           ->decorated.GetNodePool<ParentComponent>();
    for (uint32_t i = 0; i < positions.Size(); i++) {
      uint32_t parent = parentPool->Find(i)->parent.Raw();
      for (uint8_t d = 0; d < m_dimension; d++)
        positions[i].pos[d] =
            parentPositions[static_cast<size_t>(parent) * m_dimension + d];
    }
  }

  m_state->Schedule().Begin(selectPhases(m_currentLevel),
                            m_config->totalIterations);
}

template <GraphLike G> bool OpenOrdLayoutAlgorithm<G>::AdvanceLevel() {
  if (m_currentLevel == 0)
    return false;
  m_currentLevel--;
  BeginLevel();
  return true;
}

template <GraphLike G> void OpenOrdLayoutAlgorithm<G>::Tick() {
  if (m_state == nullptr)
    throw std::runtime_error(
        "OpenOrdLayoutAlgorithm::Tick called before BeginLevel");
  if (m_state->Schedule().Done())
    return;

  parallelTick(*m_state, m_state->Schedule().Current());

  m_state->Schedule().Tick();
}

template <GraphLike G>
void OpenOrdLayoutAlgorithm<G>::parallelTick(OpenOrdLevelState<Graph> &state,
                                             const AnnealingPhase &phase) {
  if (phase.densityGridEnabled)
    state.Density()->Rebuild(&m_pool);

  double maxDist = state.Physics()->MaxPairwiseDistance(&m_pool);

  auto &positions = state.Positions()->Data();
  size_t n = positions.Size();

  // Freeze every node's position before any of this round's updates run,
  // so each worker reads every *other* node (and its own starting point)
  // from this read-only snapshot rather than the live buffer -- the
  // paper's Jacobi-style parallel update (section 3.2), not the serial
  // version's Gauss-Seidel one, where a later node could see an earlier
  // node's already-updated position from the same round.
  std::vector<double> snapshot(n * m_dimension);
  for (size_t i = 0; i < n; i++)
    Copy(positions[i].pos, &snapshot[i * m_dimension], m_dimension);

  uint32_t iterationIndex = state.Schedule().IterationsElapsed();
  m_pool.ParallelFor(n, [&](size_t i) {
    state.Physics()->UpdateNode(DenseNodeID{static_cast<uint32_t>(i)}, phase,
                                maxDist, snapshot.data(), iterationIndex);
  });
}

template <GraphLike G> bool OpenOrdLayoutAlgorithm<G>::LevelDone() const {
  return m_state != nullptr && m_state->Schedule().Done();
}

template <GraphLike G> bool OpenOrdLayoutAlgorithm<G>::Done() const {
  return m_currentLevel == 0 && LevelDone();
}

template <GraphLike G>
uint8_t OpenOrdLayoutAlgorithm<G>::CurrentPhaseIndex() const {
  return m_state ? m_state->Schedule().CurrentPhaseIndex() : uint8_t{0};
}

template <GraphLike G>
uint32_t OpenOrdLayoutAlgorithm<G>::IterationsElapsed() const {
  return m_state ? m_state->Schedule().IterationsElapsed() : 0u;
}
