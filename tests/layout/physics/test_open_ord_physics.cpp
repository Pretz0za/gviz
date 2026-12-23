// OpenOrdPhysicsSystem's per-vertex greedy update (section 3): compares a
// random-jump candidate against a barrier-jump (weighted centroid) candidate
// by local energy and commits whichever is lower. Density is passed as
// nullptr throughout -- these tests isolate the attractive term and the
// edge-cutting behavior, not the density grid (covered separately).

#include "catch_amalgamated.hpp"
#include "graph/undirected_view.hpp"
#include "layout/physics/open_ord.hpp"

#include "helpers/graph_helpers.hpp"

#include <cmath>

using test_helpers::MakeGraph;

namespace {
struct Fixture {
  Graph graph;
  UndirectedView<Graph> view;
  DecoratedGraph<UndirectedView<Graph>> dg;
  DenseComponentPool<PositionComponent> *positions;

  explicit Fixture(Graph g) : graph(std::move(g)), view(&graph), dg(view) {
    dg.dimension = 2;
    positions = dg.nodeSpace.SetPool<PositionComponent>(2);
  }
};

AnnealingPhase NoCutNoRandomPhase() {
  AnnealingPhase phase;
  phase.temperature = 0.0;
  phase.attraction = 1.0;
  phase.damping = 1.0;
  phase.edgeCuttingFraction = 0.0;
  phase.densityGridEnabled = false;
  return phase;
}
} // namespace

TEST_CASE("UpdateNode does not produce NaN/Inf for two coincident points",
         "[layout][physics][open_ord]") {
  Graph g = MakeGraph(2);
  g.AddEdge(NodeID(0), NodeID(1), 1.0f);
  Fixture fx(std::move(g));
  fx.positions->Find(0)->pos[0] = 0.0;
  fx.positions->Find(0)->pos[1] = 0.0;
  fx.positions->Find(1)->pos[0] = 0.0;
  fx.positions->Find(1)->pos[1] = 0.0;

  OpenOrdPhysicsSystem<Graph>::Configuration config;
  OpenOrdPhysicsSystem<Graph> physics(fx.dg, nullptr, &config);

  AnnealingPhase phase = NoCutNoRandomPhase();
  REQUIRE_NOTHROW(physics.UpdateNode(DenseNodeID(0), phase, 0.0));

  PositionComponent *p = fx.positions->Find(0);
  REQUIRE(std::isfinite(p->pos[0]));
  REQUIRE(std::isfinite(p->pos[1]));
}

TEST_CASE("Barrier jump moves a vertex toward its neighbor's centroid",
         "[layout][physics][open_ord]") {
  Graph g = MakeGraph(2);
  g.AddEdge(NodeID(0), NodeID(1), 1.0f);
  Fixture fx(std::move(g));
  fx.positions->Find(0)->pos[0] = 0.0;
  fx.positions->Find(0)->pos[1] = 0.0;
  fx.positions->Find(1)->pos[0] = 100.0;
  fx.positions->Find(1)->pos[1] = 0.0;

  OpenOrdPhysicsSystem<Graph>::Configuration config;
  OpenOrdPhysicsSystem<Graph> physics(fx.dg, nullptr, &config);

  AnnealingPhase phase = NoCutNoRandomPhase();
  physics.UpdateNode(DenseNodeID(0), phase, 100.0);

  PositionComponent *p = fx.positions->Find(0);
  REQUIRE(p->pos[0] > 0.0); // moved toward node 1 at x=100
  REQUIRE(p->pos[0] <= 100.0);
}

TEST_CASE("Edge-cutting at full fraction isolates a vertex onto its nearest neighbor",
         "[layout][physics][open_ord]") {
  Graph g = MakeGraph(3);
  g.AddEdge(NodeID(0), NodeID(1), 1.0f); // near
  g.AddEdge(NodeID(0), NodeID(2), 1.0f); // far
  Fixture fx(std::move(g));
  fx.positions->Find(0)->pos[0] = 0.0;
  fx.positions->Find(0)->pos[1] = 0.0;
  fx.positions->Find(1)->pos[0] = 1.0;
  fx.positions->Find(1)->pos[1] = 0.0;
  fx.positions->Find(2)->pos[0] = 1000.0;
  fx.positions->Find(2)->pos[1] = 0.0;

  OpenOrdPhysicsSystem<Graph>::Configuration config;
  OpenOrdPhysicsSystem<Graph> physics(fx.dg, nullptr, &config);

  AnnealingPhase phase = NoCutNoRandomPhase();
  phase.edgeCuttingFraction = 1.0;
  phase.damping = 1.0;

  physics.UpdateNode(DenseNodeID(0), phase, 1000.0);

  PositionComponent *p = fx.positions->Find(0);
  // With damping 1.0 and only the near neighbor active, the barrier
  // candidate lands exactly on it.
  REQUIRE(p->pos[0] == Catch::Approx(1.0));
  REQUIRE(p->pos[1] == Catch::Approx(0.0));
}

TEST_CASE("An isolated vertex with no neighbors is left in place when "
         "temperature is zero",
         "[layout][physics][open_ord]") {
  Graph g = MakeGraph(1);
  Fixture fx(std::move(g));
  fx.positions->Find(0)->pos[0] = 5.0;
  fx.positions->Find(0)->pos[1] = 5.0;

  OpenOrdPhysicsSystem<Graph>::Configuration config;
  OpenOrdPhysicsSystem<Graph> physics(fx.dg, nullptr, &config);

  AnnealingPhase phase = NoCutNoRandomPhase();
  physics.UpdateNode(DenseNodeID(0), phase, 0.0);

  PositionComponent *p = fx.positions->Find(0);
  REQUIRE(p->pos[0] == Catch::Approx(5.0));
  REQUIRE(p->pos[1] == Catch::Approx(5.0));
}

TEST_CASE("MaxPairwiseDistance approximates the bounding-box diagonal",
         "[layout][physics][open_ord]") {
  Graph g = MakeGraph(3);
  Fixture fx(std::move(g));
  fx.positions->Find(0)->pos[0] = 0.0;
  fx.positions->Find(0)->pos[1] = 0.0;
  fx.positions->Find(1)->pos[0] = 3.0;
  fx.positions->Find(1)->pos[1] = 4.0;
  fx.positions->Find(2)->pos[0] = 1.0;
  fx.positions->Find(2)->pos[1] = 1.0;

  OpenOrdPhysicsSystem<Graph>::Configuration config;
  OpenOrdPhysicsSystem<Graph> physics(fx.dg, nullptr, &config);

  REQUIRE(physics.MaxPairwiseDistance() == Catch::Approx(5.0));
}
