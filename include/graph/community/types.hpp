#pragma once

#include "config/configuration.hpp"
#include "ecs/components.hpp"
#include "ecs/handle.hpp"
#include <cmath>
#include <cstdint>
#include <vector>

struct CommunityTag {};
using CommunityID = Handle<CommunityTag>;

struct CommunityComponent : Component {
  CommunityID community;
};

struct NodeSizeComponent : Component {
  double size = 1.0;
};

struct CommunityDetectionResource {
  uint32_t levelCount = 0;
  bool converged = true;
  uint32_t communityCount = 0;
};

enum class QualityFunction : uint8_t { CPM = 0, Modularity = 1 };

struct GainContext {
  double gamma;
  QualityFunction function;
  double totalWeight;
};

inline double RemovalGain(const GainContext &ctx, double weightToOldCommunity,
                          double remainingCommunitySize,
                          double remainingCommunityDeg, double nodeSize,
                          double nodeDeg) {
  if (ctx.function == QualityFunction::Modularity) {
    if (ctx.totalWeight <= 0.0)
      return 0.0;
    return -weightToOldCommunity / ctx.totalWeight +
          ctx.gamma * nodeDeg * remainingCommunityDeg /
              (2.0 * ctx.totalWeight * ctx.totalWeight);
  }
  return -weightToOldCommunity + ctx.gamma * nodeSize * remainingCommunitySize;
}

inline double AddGain(const GainContext &ctx, double weightToTargetCommunity,
                      double targetCommunitySize, double targetCommunityDeg,
                      double nodeSize, double nodeDeg) {
  if (ctx.function == QualityFunction::Modularity) {
    if (ctx.totalWeight <= 0.0)
      return 0.0;
    return weightToTargetCommunity / ctx.totalWeight -
          ctx.gamma * nodeDeg * targetCommunityDeg /
              (2.0 * ctx.totalWeight * ctx.totalWeight);
  }
  return weightToTargetCommunity - ctx.gamma * nodeSize * targetCommunitySize;
}

// The well-connectedness threshold is always expressed in CPM's cut/size
// terms, even when the move phases optimize modularity -- it is a structural
// connectivity guarantee orthogonal to the objective being optimized, not
// itself a quality function.
inline bool IsWellConnected(double cutWeight, double size, double totalSize,
                            double gamma) {
  return cutWeight >= gamma * size * (totalSize - size);
}
