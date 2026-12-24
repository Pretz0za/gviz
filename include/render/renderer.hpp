#pragma once

#include "graph/decorated_graph.hpp"
#include "render/render_query_system.hpp"
#include <cstdint>
#include <memory>
#include <string>

#ifdef GVIZ_DEBUG_CHARTS
#include "debug/chart_recorder.hpp"
#include "render/debug/chart_window.hpp"
#include "render/debug/config_window.hpp"
#endif

class Renderer {
public:
  template <GraphLike G>
  Renderer(uint32_t width, uint32_t height, const std::string &title,
           DecoratedGraph<G> &dg);
  ~Renderer();

  Renderer(const Renderer &) = delete;
  Renderer &operator=(const Renderer &) = delete;

  template <GraphLike G> bool Frame(DecoratedGraph<G> &dg);
  bool Frame();

  void SetEdgeWidthPixels(float width);
  void SetNodeColor(float r, float g, float b, float a);
  void SetEdgeColor(float r, float g, float b, float a);
  void SetBackgroundColor(float r, float g, float b, float a);

  void RequestScreenshot(std::string path);

  void SetLockToFit(bool enabled);
  bool LockToFit() const;
  void FitToBounds();
  void FitToBounds(float minX, float minY, float maxX, float maxY);

  bool KeyPressed(char key);

#ifdef GVIZ_DEBUG_CHARTS
  ChartWindow &DebugCharts();
  ConfigWindow &DebugConfigs();
#endif

private:
  Renderer(uint32_t width, uint32_t height, const std::string &title,
           bool is3D);

  bool Is3D() const;
  FrameData &FrameBuffer();
  bool ApplyFrame(const FrameData &fd);
  void MarkFrameDirty();
#ifdef GVIZ_DEBUG_CHARTS
  void SyncChartRecorder(ChartRecorderResource *resource);
#endif

  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

#include "render/renderer.tpp"
