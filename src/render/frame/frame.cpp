#include "renderer_impl.hpp"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cstring>
#include <vector>

namespace {
bool RectsOverlap(float aMinX, float aMinY, float aMaxX, float aMaxY,
                  float bMinX, float bMinY, float bMaxX, float bMaxY) {
  return aMaxX >= bMinX && aMinX <= bMaxX && aMaxY >= bMinY && aMinY <= bMaxY;
}
} // namespace

void Renderer::Impl::RefilterForView(const FrameData &fd, uint32_t fbw,
                                     uint32_t fbh) {
  culledNodeIds.clear();
  culledEdges.clear();
  culledHalfWidths.clear();
  culledEdgeColors.clear();
  culledBezierControlPoints.clear();

  if (camera.is3D) {
    culledNodeIds = fd.nodeIds;
    culledEdges = fd.edges;
    culledHalfWidths = fd.halfWidths;
    culledEdgeColors = fd.edgeColors;
    culledBezierControlPoints = fd.bezierControlPoints;
    return;
  }

  float aspect = static_cast<float>(fbw) / static_cast<float>(fbh);
  float halfH = std::max(camera.distance, kMinOrthoHalfHeight);
  float halfW = halfH * aspect;
  float rectMinX = camera.target[0] - halfW, rectMaxX = camera.target[0] + halfW;
  float rectMinY = camera.target[1] - halfH, rectMaxY = camera.target[1] + halfH;
  float wpp = camera.WorldPerPixel(static_cast<float>(fbh));

  bool hasEdgeColors = !fd.edgeColors.empty();
  bool hasNodeRects = !fd.nodeRectHalfHeights.empty();

  culledNodeIds.reserve(fd.nodeIds.size());
  for (uint32_t id : fd.nodeIds) {
    float x = fd.positions[id * 3 + 0];
    float y = fd.positions[id * 3 + 1];
    float rectH = hasNodeRects ? fd.nodeRectHalfHeights[id] : 0.0f;
    float pad = std::max(fd.radii[id], rectH) + wpp;
    if (x + pad >= rectMinX && x - pad <= rectMaxX && y + pad >= rectMinY &&
        y - pad <= rectMaxY)
      culledNodeIds.push_back(id);
  }

  size_t straightCursor = 0;
  size_t bezierCursor = 0;
  culledEdges.reserve(fd.edges.size());
  culledBezierControlPoints.reserve(fd.bezierControlPoints.size());
  culledHalfWidths.reserve(fd.halfWidths.size());
  if (hasEdgeColors)
    culledEdgeColors.reserve(fd.edgeColors.size());

  for (size_t k = 0; k < fd.halfWidths.size(); k++) {
    bool isBezier = k < fd.edgeIsBezier.size() && fd.edgeIsBezier[k] != 0;
    bool visible;
    if (isBezier) {
      const float *cp = &fd.bezierControlPoints[bezierCursor * 12];
      float minX = cp[0], maxX = cp[0], minY = cp[1], maxY = cp[1];
      for (int i = 1; i < 4; i++) {
        minX = std::min(minX, cp[i * 3 + 0]);
        maxX = std::max(maxX, cp[i * 3 + 0]);
        minY = std::min(minY, cp[i * 3 + 1]);
        maxY = std::max(maxY, cp[i * 3 + 1]);
      }
      // vsBezier treats halfWidths[iid] as a world-space half-width added
      // directly to the control-point bbox, so pad the same way here.
      float pad = fd.halfWidths[k] + wpp;
      visible = RectsOverlap(minX - pad, minY - pad, maxX + pad, maxY + pad,
                             rectMinX, rectMinY, rectMaxX, rectMaxY);
      if (visible)
        culledBezierControlPoints.insert(culledBezierControlPoints.end(), cp,
                                         cp + 12);
      bezierCursor++;
    } else {
      uint32_t a = fd.edges[straightCursor * 2];
      uint32_t b = fd.edges[straightCursor * 2 + 1];
      float ax = fd.positions[a * 3 + 0], ay = fd.positions[a * 3 + 1];
      float bx = fd.positions[b * 3 + 0], by = fd.positions[b * 3 + 1];
      float rawHalfWidth = fd.halfWidths[k] > 0.0f ? fd.halfWidths[k] : edgeWidthPx;
      float pad = rawHalfWidth * wpp + wpp;
      float minX = std::min(ax, bx), maxX = std::max(ax, bx);
      float minY = std::min(ay, by), maxY = std::max(ay, by);
      visible = RectsOverlap(minX - pad, minY - pad, maxX + pad, maxY + pad,
                             rectMinX, rectMinY, rectMaxX, rectMaxY);
      if (visible) {
        culledEdges.push_back(a);
        culledEdges.push_back(b);
      }
      straightCursor++;
    }
    if (visible) {
      culledHalfWidths.push_back(fd.halfWidths[k]);
      if (hasEdgeColors)
        culledEdgeColors.push_back(fd.edgeColors[k]);
    }
  }
}

void Renderer::Impl::RebuildBindGroup() {
  if (bindGroup)
    wgpuBindGroupRelease(bindGroup);

  WGPUBindGroupEntry entries[10] = {};
  entries[0] = WGPUBindGroupEntry{
      .binding = 0, .buffer = globalsBuf, .size = sizeof(GlobalsUBO)};
  entries[1] = WGPUBindGroupEntry{
      .binding = 1, .buffer = positionsBuf, .size = positionsCapacity};
  entries[2] = WGPUBindGroupEntry{
      .binding = 2, .buffer = nodeIdsBuf, .size = nodeIdsCapacity};
  entries[3] = WGPUBindGroupEntry{
      .binding = 3, .buffer = edgesBuf, .size = edgesCapacity};
  entries[4] = WGPUBindGroupEntry{
      .binding = 4, .buffer = radiusBuf, .size = radiusCapacity};
  entries[5] = WGPUBindGroupEntry{
      .binding = 5, .buffer = colorBuf, .size = colorCapacity};
  entries[6] = WGPUBindGroupEntry{
      .binding = 6, .buffer = edgeColorBuf, .size = edgeColorCapacity};
  entries[7] = WGPUBindGroupEntry{.binding = 7,
                                  .buffer = bezierControlPointsBuf,
                                  .size = bezierControlPointsCapacity};
  entries[8] = WGPUBindGroupEntry{
      .binding = 8, .buffer = halfWidthsBuf, .size = halfWidthsCapacity};
  entries[9] = WGPUBindGroupEntry{.binding = 9,
                                  .buffer = nodeRectHalfHeightsBuf,
                                  .size = nodeRectHalfHeightsCapacity};

  bindGroup = wgpuDeviceCreateBindGroup(
      device, WgpuPtr(WGPUBindGroupDescriptor{
                  .label = {"render bind group", WGPU_STRLEN},
                  .layout = bindGroupLayout,
                  .entryCount = 10,
                  .entries = entries,
              }));
  bindGroupDirty = false;
}

bool Renderer::Impl::ApplyFrame(const FrameData &fd) {
  if (!window || glfwWindowShouldClose(window))
    return false;

  glfwPollEvents();

  int fbw, fbh;
  glfwGetFramebufferSize(window, &fbw, &fbh);
  if (fbw == 0 || fbh == 0)
    return true;
  if (static_cast<uint32_t>(fbw) != surfaceConfig.width ||
      static_cast<uint32_t>(fbh) != surfaceConfig.height) {
    surfaceConfig.width = static_cast<uint32_t>(fbw);
    surfaceConfig.height = static_cast<uint32_t>(fbh);
    wgpuSurfaceConfigure(surface, &surfaceConfig);
    CreateDepthTexture(surfaceConfig.width, surfaceConfig.height);
    viewDirty = true;
  }

  FrameCameraIfNeeded(fd);

  bool needsRefilter = frameDataDirty || viewDirty;
  if (needsRefilter)
    RefilterForView(fd, static_cast<uint32_t>(fbw), static_cast<uint32_t>(fbh));

  size_t posBytes = std::max<size_t>(fd.positions.size() * sizeof(float), 1);
  size_t nodeIdBytes =
      std::max<size_t>(culledNodeIds.size() * sizeof(uint32_t), 1);
  size_t edgeBytes = std::max<size_t>(culledEdges.size() * sizeof(uint32_t), 1);
  size_t radiusBytes = std::max<size_t>(fd.radii.size() * sizeof(float), 1);
  size_t colorBytes = std::max<size_t>(fd.colors.size() * sizeof(uint32_t), 1);
  size_t edgeColorBytes =
      std::max<size_t>(culledEdgeColors.size() * sizeof(uint32_t), 1);
  size_t bezierControlPointsBytes =
      std::max<size_t>(culledBezierControlPoints.size() * sizeof(float), 1);

  // Straight edges without their own HalfWidthComponent upload as 0.0f; the
  // edge shader substitutes G.edgeWidthPx for them at draw time, so no
  // per-edge CPU fixup pass is needed here.
  size_t halfWidthsBytes =
      std::max<size_t>(culledHalfWidths.size() * sizeof(float), 1);

  size_t nodeRectHalfHeightsBytes =
      std::max<size_t>(fd.nodeRectHalfHeights.size() * sizeof(float), 1);

  EnsureBuffer(positionsBuf, positionsCapacity, posBytes,
              WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst,
              "render positions");
  EnsureBuffer(nodeIdsBuf, nodeIdsCapacity, nodeIdBytes,
              WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst,
              "render node ids");
  EnsureBuffer(edgesBuf, edgesCapacity, edgeBytes,
              WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst,
              "render edges");
  EnsureBuffer(radiusBuf, radiusCapacity, radiusBytes,
              WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst,
              "render radius");
  EnsureBuffer(colorBuf, colorCapacity, colorBytes,
              WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst,
              "render color");
  EnsureBuffer(edgeColorBuf, edgeColorCapacity, edgeColorBytes,
              WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst,
              "render edge color");
  EnsureBuffer(bezierControlPointsBuf, bezierControlPointsCapacity,
              bezierControlPointsBytes,
              WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst,
              "render bezier control points");
  EnsureBuffer(halfWidthsBuf, halfWidthsCapacity, halfWidthsBytes,
              WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst,
              "render half widths");
  EnsureBuffer(nodeRectHalfHeightsBuf, nodeRectHalfHeightsCapacity,
              nodeRectHalfHeightsBytes,
              WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst,
              "render node rect half heights");

  // bindGroupDirty is also our signal that EnsureBuffer just (re)allocated a
  // buffer above, so its contents are stale/undefined; it must force an
  // upload here even when frameDataDirty/viewDirty are both false.
  if (frameDataDirty || viewDirty || bindGroupDirty) {
    if (!fd.positions.empty())
      wgpuQueueWriteBuffer(queue, positionsBuf, 0, fd.positions.data(),
                           fd.positions.size() * sizeof(float));
    if (!culledNodeIds.empty())
      wgpuQueueWriteBuffer(queue, nodeIdsBuf, 0, culledNodeIds.data(),
                           culledNodeIds.size() * sizeof(uint32_t));
    if (!culledEdges.empty())
      wgpuQueueWriteBuffer(queue, edgesBuf, 0, culledEdges.data(),
                           culledEdges.size() * sizeof(uint32_t));
    if (!fd.radii.empty())
      wgpuQueueWriteBuffer(queue, radiusBuf, 0, fd.radii.data(),
                           fd.radii.size() * sizeof(float));
    if (!fd.colors.empty())
      wgpuQueueWriteBuffer(queue, colorBuf, 0, fd.colors.data(),
                           fd.colors.size() * sizeof(uint32_t));
    if (!culledEdgeColors.empty())
      wgpuQueueWriteBuffer(queue, edgeColorBuf, 0, culledEdgeColors.data(),
                           culledEdgeColors.size() * sizeof(uint32_t));
    if (!culledBezierControlPoints.empty())
      wgpuQueueWriteBuffer(queue, bezierControlPointsBuf, 0,
                           culledBezierControlPoints.data(),
                           culledBezierControlPoints.size() * sizeof(float));
    if (!culledHalfWidths.empty())
      wgpuQueueWriteBuffer(queue, halfWidthsBuf, 0, culledHalfWidths.data(),
                           culledHalfWidths.size() * sizeof(float));
    if (!fd.nodeRectHalfHeights.empty())
      wgpuQueueWriteBuffer(queue, nodeRectHalfHeightsBuf, 0,
                           fd.nodeRectHalfHeights.data(),
                           fd.nodeRectHalfHeights.size() * sizeof(float));
    frameDataDirty = false;
    viewDirty = false;
  }

  if (bindGroupDirty)
    RebuildBindGroup();

  GlobalsUBO globals{};
  ComputeViewProj(globals.viewProj, static_cast<uint32_t>(fbw),
                 static_cast<uint32_t>(fbh));
  globals.viewport[0] = static_cast<float>(fbw);
  globals.viewport[1] = static_cast<float>(fbh);
  globals.worldPerPixel = camera.WorldPerPixel(static_cast<float>(fbh));
  globals.edgeWidthPx = edgeWidthPx;
  camera.Basis(globals.cameraRight, globals.cameraUp);
  std::memcpy(globals.nodeColor, nodeColor, sizeof(globals.nodeColor));
  std::memcpy(globals.edgeColor, edgeColor, sizeof(globals.edgeColor));
  globals.useEdgeColors = fd.edgeColors.empty() ? 0u : 1u;
  wgpuQueueWriteBuffer(queue, globalsBuf, 0, &globals, sizeof(globals));

  WGPUSurfaceTexture surfaceTexture;
  wgpuSurfaceGetCurrentTexture(surface, &surfaceTexture);
  if (surfaceTexture.status !=
          WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
      surfaceTexture.status !=
          WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
    if (surfaceTexture.texture)
      wgpuTextureRelease(surfaceTexture.texture);
    return true;
  }

#ifdef GVIZ_DEBUG_CHARTS
  debugCharts.NewFrame();
#endif

  WGPUTextureView frame = wgpuTextureCreateView(surfaceTexture.texture, nullptr);
  WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(
      device,
      WgpuPtr(WGPUCommandEncoderDescriptor{.label = {"render", WGPU_STRLEN}}));

  WGPURenderPassColorAttachment colorAttachment{
      .view = frame,
      .depthSlice = WGPU_DEPTH_SLICE_UNDEFINED,
      .loadOp = WGPULoadOp_Clear,
      .storeOp = WGPUStoreOp_Store,
      .clearValue = {bgColor[0], bgColor[1], bgColor[2], bgColor[3]},
  };
  WGPURenderPassDepthStencilAttachment depthAttachment{
      .view = depthView,
      .depthLoadOp = WGPULoadOp_Clear,
      .depthStoreOp = WGPUStoreOp_Store,
      .depthClearValue = 1.0f,
  };
  WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(
      encoder, WgpuPtr(WGPURenderPassDescriptor{
                   .label = {"render pass", WGPU_STRLEN},
                   .colorAttachmentCount = 1,
                   .colorAttachments = &colorAttachment,
                   .depthStencilAttachment = &depthAttachment,
               }));

  wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
  wgpuRenderPassEncoderSetPipeline(pass, edgePipeline);
  wgpuRenderPassEncoderDraw(
      pass, 6, static_cast<uint32_t>(culledEdges.size() / 2), 0, 0);
  wgpuRenderPassEncoderSetPipeline(pass, bezierPipeline);
  wgpuRenderPassEncoderDraw(pass, 6,
                           static_cast<uint32_t>(culledHalfWidths.size()),
                           0, 0);
  wgpuRenderPassEncoderSetPipeline(pass, nodePipeline);
  wgpuRenderPassEncoderDraw(pass, 6,
                           static_cast<uint32_t>(culledNodeIds.size()), 0, 0);

#ifdef GVIZ_DEBUG_CHARTS
  debugCharts.Draw(pass);
#endif

  wgpuRenderPassEncoderEnd(pass);
  wgpuRenderPassEncoderRelease(pass);

  EncodeScreenshotCopy(encoder, surfaceTexture.texture,
                      static_cast<uint32_t>(fbw), static_cast<uint32_t>(fbh));

  WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, nullptr);
  wgpuQueueSubmit(queue, 1, &commands);
  wgpuSurfacePresent(surface);

  WriteScreenshot(static_cast<uint32_t>(fbw), static_cast<uint32_t>(fbh));

  wgpuCommandBufferRelease(commands);
  wgpuCommandEncoderRelease(encoder);
  wgpuTextureViewRelease(frame);
  wgpuTextureRelease(surfaceTexture.texture);
  return true;
}
