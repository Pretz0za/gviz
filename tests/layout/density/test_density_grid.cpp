// DensityGridSystem is OpenOrd's O(n) repulsive density term (Dxi, section
// 3): it bins current positions into a grid and answers point queries in
// O(1). Tested in isolation against small, known point distributions.

#include "catch_amalgamated.hpp"
#include "layout/density/density_grid.hpp"

#include "helpers/graph_helpers.hpp"

using test_helpers::Decorate;
using test_helpers::MakeGraph;
using test_helpers::SetPosition;
using test_helpers::WithPositions;

TEST_CASE("A cluster of points registers higher density than an empty region",
         "[layout][density]") {
  Graph g = MakeGraph(5);
  DecoratedGraph<Graph> dg = Decorate(g, 2);
  auto *positions = WithPositions(dg, 2);

  SetPosition(positions, 0, {0.0, 0.0});
  SetPosition(positions, 1, {1.0, 0.0});
  SetPosition(positions, 2, {0.0, 1.0});
  SetPosition(positions, 3, {1.0, 1.0});
  SetPosition(positions, 4, {100.0, 100.0});

  DensityGridSystem<Graph>::Configuration config;
  config.resolution = 10;
  DensityGridSystem<Graph> density(dg, &config);
  density.Rebuild();

  double clusterPoint[2] = {0.5, 0.5};
  double farPoint[2] = {100.0, 0.0};

  REQUIRE(density.DensityAt(clusterPoint) > density.DensityAt(farPoint));
}

TEST_CASE("Density weight scales the returned value linearly", "[layout][density]") {
  Graph g = MakeGraph(2);
  DecoratedGraph<Graph> dg = Decorate(g, 2);
  auto *positions = WithPositions(dg, 2);
  SetPosition(positions, 0, {0.0, 0.0});
  SetPosition(positions, 1, {0.0, 0.0});

  DensityGridSystem<Graph>::Configuration config;
  config.resolution = 4;
  config.weight = 3.0;
  DensityGridSystem<Graph> density(dg, &config);
  density.Rebuild();

  double point[2] = {0.0, 0.0};
  REQUIRE(density.DensityAt(point) == Catch::Approx(6.0)); // 2 points * weight 3
}

TEST_CASE("An empty graph's grid reports zero density everywhere",
         "[layout][density]") {
  Graph g = MakeGraph(0);
  DecoratedGraph<Graph> dg = Decorate(g, 2);
  WithPositions(dg, 2);

  DensityGridSystem<Graph>::Configuration config;
  DensityGridSystem<Graph> density(dg, &config);
  density.Rebuild();

  double point[2] = {0.0, 0.0};
  REQUIRE(density.DensityAt(point) == Catch::Approx(0.0));
}
