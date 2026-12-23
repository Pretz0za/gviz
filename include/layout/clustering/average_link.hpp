#pragma once

#include "config/configuration.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <queue>
#include <unordered_map>
#include <vector>

// A candidate merge edge from the derived graph G' (section 3.4): u/v are
// dense node ids in the graph being clustered, distance is the Euclidean
// distance between their positions in the proxy drawing.
struct ClusterCandidateEdge {
  uint32_t u;
  uint32_t v;
  double distance;
};

struct ClusterResult {
  // why not use the ecs for clusteOf?
  std::vector<uint32_t> clusterOf;
  uint32_t clusterCount = 0;
};

// Average/centroid-link agglomerative clustering (section 3.4): starts with
// every node in its own cluster and repeatedly merges the pair of clusters
// (restricted to pairs connected by a candidate edge) with the smallest
// distance between centroids, stopping once no remaining candidate pair is
// within the distance threshold.
class AverageLinkClustering {
public:
  class Configuration : public IConfiguration {
  public:
    Configuration() = default;

    bool autoSelectThreshold = true;
    double distanceThreshold = 1.0;

    Configuration WithAutoSelectThreshold(bool v) { autoSelectThreshold = v; return *this; }
    Configuration WithDistanceThreshold(double v) { distanceThreshold = v; return *this; }

    std::vector<ConfigField> Fields() override {
      return {
          {"Auto Select Threshold", &autoSelectThreshold, ConfigFieldType::Bool, 0.0, 1.0},
          {"Distance Threshold", &distanceThreshold, ConfigFieldType::Double, 0.0, 1.0e7},
      };
    }
  };

  explicit AverageLinkClustering(Configuration *config)
      : m_config(RequireConfiguration(config)) {}

  // Locates the point on the normalized-rank-vs-normalized-distance curve
  // where the local slope first reaches 45 degrees (section 3.4): sorts the
  // distances ascending, normalizes both axes to [0,1], and returns the
  // distance at the first index whose slope since the previous index is
  // >= 1.0, falling back to the maximum distance if the curve never gets
  // that steep.
  static double SelectThresholdByRankSlope(std::vector<double> distances) {
    if (distances.empty())
      return 0.0;
    std::sort(distances.begin(), distances.end());

    double minD = distances.front();
    double maxD = distances.back();
    double range = maxD - minD;
    if (range < 1e-12)
      return maxD;

    size_t n = distances.size();
    for (size_t i = 1; i < n; i++) {
      double rankStep = 1.0 / static_cast<double>(n - 1);
      double distStep = (distances[i] - distances[i - 1]) / range;
      if (distStep / rankStep >= 1.0)
        return distances[i];
    }
    return maxD;
  }

  ClusterResult Cluster(uint32_t nodeCount, const double *positions,
                        uint8_t dimension,
                        const std::vector<ClusterCandidateEdge> &edges) const {
    double threshold = m_config->distanceThreshold;
    if (m_config->autoSelectThreshold) {
      std::vector<double> distances;
      distances.reserve(edges.size());
      for (const ClusterCandidateEdge &e : edges)
        distances.push_back(e.distance);
      threshold = SelectThresholdByRankSlope(std::move(distances));
    }

    std::vector<uint32_t> parent(nodeCount);
    std::vector<uint32_t> clusterSize(nodeCount, 1);
    std::vector<uint32_t> version(nodeCount, 0);
    std::vector<std::vector<double>> centroid(nodeCount);
    for (uint32_t i = 0; i < nodeCount; i++) {
      parent[i] = i;
      centroid[i].assign(positions + static_cast<size_t>(i) * dimension,
                         positions + static_cast<size_t>(i + 1) * dimension);
    }

    std::function<uint32_t(uint32_t)> find = [&](uint32_t x) {
      while (parent[x] != x) {
        parent[x] = parent[parent[x]];
        x = parent[x];
      }
      return x;
    };

    auto centroidDistance = [&](uint32_t a, uint32_t b) {
      double sum = 0.0;
      for (uint8_t d = 0; d < dimension; d++) {
        double diff = centroid[a][d] - centroid[b][d];
        sum += diff * diff;
      }
      return std::sqrt(sum);
    };

    struct HeapEntry {
      double dist;
      uint32_t a, b, verA, verB;
    };
    struct Cmp {
      bool operator()(const HeapEntry &l, const HeapEntry &r) const {
        return l.dist > r.dist;
      }
    };
    std::priority_queue<HeapEntry, std::vector<HeapEntry>, Cmp> heap;

    for (const ClusterCandidateEdge &e : edges) {
      uint32_t a = find(e.u), b = find(e.v);
      if (a == b)
        continue;
      heap.push({centroidDistance(a, b), a, b, version[a], version[b]});
    }

    while (!heap.empty()) {
      HeapEntry top = heap.top();
      heap.pop();
      uint32_t a = find(top.a), b = find(top.b);
      if (a == b)
        continue;
      if (version[a] != top.verA || version[b] != top.verB) {
        heap.push({centroidDistance(a, b), a, b, version[a], version[b]});
        continue;
      }
      if (top.dist > threshold)
        continue;

      uint32_t sizeA = clusterSize[a], sizeB = clusterSize[b];
      for (uint8_t d = 0; d < dimension; d++)
        centroid[a][d] = (centroid[a][d] * sizeA + centroid[b][d] * sizeB) /
                         static_cast<double>(sizeA + sizeB);
      clusterSize[a] = sizeA + sizeB;
      parent[b] = a;
      version[a]++;
    }

    ClusterResult result;
    result.clusterOf.resize(nodeCount);
    std::unordered_map<uint32_t, uint32_t> remap;
    for (uint32_t i = 0; i < nodeCount; i++) {
      uint32_t root = find(i);
      auto it = remap.find(root);
      uint32_t id;
      if (it == remap.end()) {
        id = static_cast<uint32_t>(remap.size());
        remap.emplace(root, id);
      } else {
        id = it->second;
      }
      result.clusterOf[i] = id;
    }
    result.clusterCount = static_cast<uint32_t>(remap.size());
    return result;
  }

private:
  Configuration *m_config;
};
