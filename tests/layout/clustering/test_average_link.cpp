// AverageLinkClustering (section 3.4): small synthetic fixtures exercising
// the merge-by-centroid-distance rule and the 45-degree auto-threshold
// selector in isolation.

#include "catch_amalgamated.hpp"
#include "layout/clustering/average_link.hpp"

TEST_CASE("Two obviously-close points merge into one cluster",
         "[layout][clustering][average_link]") {
  double positions[4] = {0.0, 0.0, 0.1, 0.1};
  std::vector<ClusterCandidateEdge> edges = {{0, 1, 0.1414}};

  AverageLinkClustering::Configuration config;
  config.autoSelectThreshold = false;
  config.distanceThreshold = 1.0;
  AverageLinkClustering clustering(&config);

  ClusterResult result = clustering.Cluster(2, positions, 2, edges);

  REQUIRE(result.clusterCount == 1);
  REQUIRE(result.clusterOf[0] == result.clusterOf[1]);
}

TEST_CASE("Two far-apart points stay in separate clusters",
         "[layout][clustering][average_link]") {
  double positions[4] = {0.0, 0.0, 1000.0, 1000.0};
  std::vector<ClusterCandidateEdge> edges = {{0, 1, 1414.21}};

  AverageLinkClustering::Configuration config;
  config.autoSelectThreshold = false;
  config.distanceThreshold = 1.0;
  AverageLinkClustering clustering(&config);

  ClusterResult result = clustering.Cluster(2, positions, 2, edges);

  REQUIRE(result.clusterCount == 2);
  REQUIRE(result.clusterOf[0] != result.clusterOf[1]);
}

TEST_CASE("Isolated nodes with no candidate edges stay in their own cluster",
         "[layout][clustering][average_link]") {
  double positions[6] = {0.0, 0.0, 5.0, 5.0, 9.0, 9.0};
  std::vector<ClusterCandidateEdge> edges = {};

  AverageLinkClustering::Configuration config;
  config.autoSelectThreshold = false;
  config.distanceThreshold = 1000.0;
  AverageLinkClustering clustering(&config);

  ClusterResult result = clustering.Cluster(3, positions, 2, edges);

  REQUIRE(result.clusterCount == 3);
}

TEST_CASE("Rank-slope auto-threshold lands below the trailing outliers",
         "[layout][clustering][average_link]") {
  std::vector<double> distances = {1.0, 1.1, 1.2, 1.3, 50.0, 50.1};
  double threshold = AverageLinkClustering::SelectThresholdByRankSlope(distances);

  REQUIRE(threshold < 50.1);
  REQUIRE(threshold >= 1.3);
}

TEST_CASE("Rank-slope auto-threshold on a uniform ramp (constant 45-degree "
         "slope) picks the first step",
         "[layout][clustering][average_link]") {
  std::vector<double> distances = {1.0, 2.0, 3.0, 4.0, 5.0};
  double threshold = AverageLinkClustering::SelectThresholdByRankSlope(distances);

  REQUIRE(threshold == Catch::Approx(2.0));
}

TEST_CASE("Rank-slope auto-threshold finds the interior jump, not just the max",
         "[layout][clustering][average_link]") {
  std::vector<double> distances = {1.0, 1.1, 1.2, 50.0, 50.1, 50.2, 50.3};
  double threshold = AverageLinkClustering::SelectThresholdByRankSlope(distances);

  REQUIRE(threshold == Catch::Approx(50.0));
}
