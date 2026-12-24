#pragma once

#include "camera/camera.hpp"
#include "gpu/render_internal.hpp"
#include "render/renderer.hpp"

#include <string>
#include <unordered_set>
#include <vector>
#include <webgpu/webgpu.h>

#ifdef GVIZ_DEBUG_CHARTS
#include "render/debug/chart_overlay.hpp"
#endif

struct GlobalsUBO {
  float viewProj[16];
  float viewport[2];
  float worldPerPixel; // world-space size of one screen pixel; used to keep
                       // node antialiasing ~1px wide regardless of zoom
  float edgeWidthPx;   // fallback half-width for straight edges with no
                       // HalfWidthComponent (0 in the storage buffer);
                       // also fills the pad WGSL needs before the next vec4f
  float nodeColor[4];
  float edgeColor[4];
  float cameraRight[3]; // billboard basis nodes are expanded along, in world
                        // space, so node radius is a world-space size
  float _padR;          // WGSL aligns the next vec3f to 16 bytes
  float cameraUp[3];
  uint32_t useEdgeColors; // u32 only needs 4-byte alignment, so this packs
                          // right after cameraUp with no padding; the struct
                          // is then already a multiple of 16 bytes (144)
};

struct Renderer::Impl {
  GLFWwindow *window = nullptr;
  WGPUInstance instance = nullptr;
  WGPUSurface surface = nullptr;
  WGPUAdapter adapter = nullptr;
  WGPUDevice device = nullptr;
  WGPUQueue queue = nullptr;
  WGPUTextureFormat surfaceFormat = WGPUTextureFormat_Undefined;
  WGPUSurfaceConfiguration surfaceConfig{};

  WGPUShaderModule shaderModule = nullptr;
  WGPUBindGroupLayout bindGroupLayout = nullptr;
  WGPUPipelineLayout pipelineLayout = nullptr;
  WGPURenderPipeline nodePipeline = nullptr;
  WGPURenderPipeline edgePipeline = nullptr;
  WGPURenderPipeline bezierPipeline = nullptr;

  WGPUTextureFormat depthFormat = WGPUTextureFormat_Depth24Plus;
  WGPUTexture depthTexture = nullptr;
  WGPUTextureView depthView = nullptr;

  WGPUBuffer globalsBuf = nullptr;
  WGPUBuffer positionsBuf = nullptr;
  WGPUBuffer nodeIdsBuf = nullptr;
  WGPUBuffer edgesBuf = nullptr;
  WGPUBuffer radiusBuf = nullptr;
  WGPUBuffer colorBuf = nullptr;
  WGPUBuffer edgeColorBuf = nullptr;
  WGPUBuffer bezierControlPointsBuf = nullptr;
  WGPUBuffer halfWidthsBuf = nullptr;
  WGPUBuffer nodeRectHalfHeightsBuf = nullptr;
  WGPUBindGroup bindGroup = nullptr;

  size_t positionsCapacity = 0;
  size_t nodeIdsCapacity = 0;
  size_t edgesCapacity = 0;
  size_t radiusCapacity = 0;
  size_t colorCapacity = 0;
  size_t edgeColorCapacity = 0;
  size_t bezierControlPointsCapacity = 0;
  size_t halfWidthsCapacity = 0;
  size_t nodeRectHalfHeightsCapacity = 0;
  bool bindGroupDirty = true;
  bool frameDataDirty = true;
  bool viewDirty = true;

  FrameData frameData;

  std::vector<uint32_t> culledNodeIds;
  std::vector<uint32_t> culledEdges;
  std::vector<float> culledHalfWidths;
  std::vector<uint32_t> culledEdgeColors;
  std::vector<float> culledBezierControlPoints;

  float edgeWidthPx = 2.0f;
  float nodeColor[4] = {0.85f, 0.85f, 0.95f, 1.0f};
  float edgeColor[4] = {0.45f, 0.5f, 0.6f, 0.8f};
  float bgColor[4] = {0.08f, 0.09f, 0.11f, 1.0f};

  OrbitCamera camera;

  bool haveLastCursor = false;
  double lastCursorX = 0.0;
  double lastCursorY = 0.0;
  bool orbitDragging = false; // left button: 3D orbit, no-op in 2D
  bool panDragging = false;   // right/middle button: pan, both 2D and 3D

  bool screenshotCopySupported = false;
  std::string pendingScreenshotPath;
  WGPUBuffer screenshotBuf = nullptr;
  size_t screenshotBufCapacity = 0;
  uint32_t screenshotCounter = 0;

  std::unordered_set<int> pendingKeyPresses;

#ifdef GVIZ_DEBUG_CHARTS
  ChartOverlay debugCharts;
#endif

  ~Impl();

  bool Init(uint32_t width, uint32_t height, const std::string &title);
  bool CreatePipelines();
  bool CreateDepthTexture(uint32_t width, uint32_t height);
  WGPUBuffer CreateBuffer(size_t size, WGPUBufferUsage usage,
                          const char *label);
  bool EnsureBuffer(WGPUBuffer &buf, size_t &capacity, size_t neededBytes,
                    WGPUBufferUsage usage, const char *label);
  void RebuildBindGroup();
  bool ApplyFrame(const FrameData &fd);
  void RefilterForView(const FrameData &fd, uint32_t fbw, uint32_t fbh);
  void FrameCameraIfNeeded(const FrameData &fd);
  void FitToBounds();
  void FitToBounds(float minX, float minY, float maxX, float maxY);
  void ComputeViewProj(float outMat[16], uint32_t fbw, uint32_t fbh) const;
  bool ConsumeKeyPress(int key);

  void EncodeScreenshotCopy(WGPUCommandEncoder encoder, WGPUTexture source,
                            uint32_t fbw, uint32_t fbh);
  void WriteScreenshot(uint32_t fbw, uint32_t fbh);

  static void OnMouseButton(GLFWwindow *window, int button, int action,
                            int mods);
  static void OnCursorPos(GLFWwindow *window, double x, double y);
  static void OnScroll(GLFWwindow *window, double xoffset, double yoffset);
  static void OnKey(GLFWwindow *window, int key, int scancode, int action,
                    int mods);
};
