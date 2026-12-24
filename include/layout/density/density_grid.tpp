#pragma once

#include "concept/graphLike.hpp"
#include "config/configuration.hpp"
#include "ecs/exceptions.hpp"
#include "layout/density/density_grid.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

template <GraphLike G>
DensityGridSystem<G>::DensityGridSystem(DecoratedGraph<G> &dg, Configuration *config)
    : m_config(RequireConfiguration(config)),
      m_positions(dg.template GetNodePool<PositionComponent>()) {
  if (m_positions == nullptr)
    throw MissingResourceException<PositionComponent>();
}

template <GraphLike G> void DensityGridSystem<G>::Rebuild(ThreadPool *pool) {
  m_resolution = std::max<uint32_t>(1, m_config->resolution);

  auto &data = m_positions->Data();
  size_t n = data.Size();
  double minX = std::numeric_limits<double>::infinity(), maxX = -minX;
  double minY = std::numeric_limits<double>::infinity(), maxY = -minY;
  for (auto &p : data) {
    minX = std::fmin(minX, p.pos[0]);
    maxX = std::fmax(maxX, p.pos[0]);
    minY = std::fmin(minY, p.pos[1]);
    maxY = std::fmax(maxY, p.pos[1]);
  }
  if (n == 0)
    minX = maxX = minY = maxY = 0.0;

  // Cell size adapts to the live extent (so the grid stays fine-grained
  // enough to discriminate crowding at whatever scale the layout currently
  // occupies) but never drops below the configured floor -- an
  // unconditionally adaptive size would make density scale-invariant under
  // uniform contraction (every point keeps the same relative cell as the
  // whole layout shrinks), removing the one force meant to resist collapse.
  double floor = std::max(m_config->cellSize, 1e-9);
  m_cellSizeX = std::max(floor, (maxX - minX) / static_cast<double>(m_resolution));
  m_cellSizeY = std::max(floor, (maxY - minY) / static_cast<double>(m_resolution));

  double spanX = static_cast<double>(m_resolution) * m_cellSizeX;
  double spanY = static_cast<double>(m_resolution) * m_cellSizeY;
  m_minX = (minX + maxX) / 2.0 - spanX / 2.0;
  m_minY = (minY + maxY) / 2.0 - spanY / 2.0;

  size_t cellCount = static_cast<size_t>(m_resolution) * m_resolution;
  m_counts.assign(cellCount, 0u);

  if (pool == nullptr || pool->ThreadCount() <= 1 || n < 2 * pool->ThreadCount()) {
    for (auto &p : data)
      m_counts[cellIndex(p.pos[0], p.pos[1])]++;
    return;
  }

  size_t workerCount = pool->ThreadCount();
  std::vector<std::vector<uint32_t>> local(workerCount, std::vector<uint32_t>(cellCount, 0u));
  size_t chunk = (n + workerCount - 1) / workerCount;
  pool->ParallelFor(workerCount, [&](size_t w) {
    size_t begin = w * chunk;
    size_t end = std::min(n, begin + chunk);
    std::vector<uint32_t> &histogram = local[w];
    for (size_t i = begin; i < end; i++)
      histogram[cellIndex(data[i].pos[0], data[i].pos[1])]++;
  });

  for (const std::vector<uint32_t> &histogram : local)
    for (size_t c = 0; c < cellCount; c++)
      m_counts[c] += histogram[c];
}

template <GraphLike G>
uint32_t DensityGridSystem<G>::cellIndex(double x, double y) const {
  int32_t cx = static_cast<int32_t>((x - m_minX) / m_cellSizeX);
  int32_t cy = static_cast<int32_t>((y - m_minY) / m_cellSizeY);
  cx = std::clamp(cx, 0, static_cast<int32_t>(m_resolution) - 1);
  cy = std::clamp(cy, 0, static_cast<int32_t>(m_resolution) - 1);
  return static_cast<uint32_t>(cy) * m_resolution + static_cast<uint32_t>(cx);
}

template <GraphLike G>
double DensityGridSystem<G>::DensityAt(const double *point) const {
  if (m_counts.empty())
    return 0.0;
  return m_config->weight *
         static_cast<double>(m_counts[cellIndex(point[0], point[1])]);
}
