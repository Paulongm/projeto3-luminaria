#include "lens.h"
#include "error.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <sstream>

Lens::Lens (WGPUDevice device, WGPUTextureFormat format, const std::string& wgslPath)
: m_device(device), m_format(format), m_pipeline(nullptr), m_uniform(nullptr), m_frame(nullptr),
  m_bindGroup(nullptr), m_width(0), m_height(0)
{
  std::ifstream file(wgslPath);
  if (!file) Error::Fatal("could not open WGSL file: " + wgslPath);
  std::stringstream ss;
  ss << file.rdbuf();
  std::string code = ss.str();

  WGPUShaderSourceWGSL source = {};
  source.chain.sType = WGPUSType_ShaderSourceWGSL;
  source.code = {code.c_str(), code.size()};
  WGPUShaderModuleDescriptor moduleDesc = {};
  moduleDesc.nextInChain = &source.chain;
  WGPUShaderModule module = wgpuDeviceCreateShaderModule(device, &moduleDesc);

  WGPUColorTargetState color = {};
  color.format = format;
  color.writeMask = WGPUColorWriteMask_All;
  WGPUFragmentState fragment = {};
  fragment.module = module;
  fragment.entryPoint = {"fs_main", WGPU_STRLEN};
  fragment.targetCount = 1;
  fragment.targets = &color;
  WGPURenderPipelineDescriptor desc = {};   // no layout given: derived from the shader
  desc.vertex.module = module;
  desc.vertex.entryPoint = {"vs_main", WGPU_STRLEN};
  desc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
  desc.multisample.count = 1;
  desc.multisample.mask = 0xFFFFFFFF;
  desc.fragment = &fragment;
  m_pipeline = wgpuDeviceCreateRenderPipeline(device, &desc);
  wgpuShaderModuleRelease(module);

  WGPUBufferDescriptor bufferDesc = {};
  bufferDesc.size = 6 * sizeof(float);
  bufferDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
  m_uniform = wgpuDeviceCreateBuffer(device, &bufferDesc);
}

LensPtr Lens::Make (WGPUDevice device, WGPUTextureFormat format, const std::string& wgslPath)
{
  return LensPtr(new Lens(device, format, wgslPath));
}

Lens::~Lens ()
{
  if (m_bindGroup) wgpuBindGroupRelease(m_bindGroup);
  if (m_frame) wgpuTextureRelease(m_frame);
  wgpuBufferRelease(m_uniform);
  wgpuRenderPipelineRelease(m_pipeline);
}

WGPUTexture Lens::Frame (int width, int height)
{
  if (m_frame && width == m_width && height == m_height) return m_frame;
  if (m_bindGroup) wgpuBindGroupRelease(m_bindGroup);
  if (m_frame) wgpuTextureRelease(m_frame);
  m_width = width;
  m_height = height;

  WGPUTextureDescriptor desc = {};
  desc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
  desc.dimension = WGPUTextureDimension_2D;
  desc.size = {(uint32_t) width, (uint32_t) height, 1};
  desc.format = m_format;
  desc.mipLevelCount = 1;
  desc.sampleCount = 1;
  m_frame = wgpuDeviceCreateTexture(m_device, &desc);

  WGPUTextureView view = wgpuTextureCreateView(m_frame, nullptr);
  std::array<WGPUBindGroupEntry, 2> entries = {};
  entries[0].binding = 0;
  entries[0].textureView = view;
  entries[1].binding = 1;
  entries[1].buffer = m_uniform;
  entries[1].size = 6 * sizeof(float);
  WGPUBindGroupLayout layout = wgpuRenderPipelineGetBindGroupLayout(m_pipeline, 0);
  WGPUBindGroupDescriptor groupDesc = {};
  groupDesc.layout = layout;
  groupDesc.entryCount = entries.size();
  groupDesc.entries = entries.data();
  m_bindGroup = wgpuDeviceCreateBindGroup(m_device, &groupDesc);
  wgpuBindGroupLayoutRelease(layout);
  wgpuTextureViewRelease(view);
  return m_frame;
}

void Lens::Draw (WGPUTexture target, float x, float y, float zoom)
{
  float width = (float) wgpuTextureGetWidth(target), height = (float) wgpuTextureGetHeight(target);
  float side = std::min(0.42f * width, 0.72f * height);
  float margin = 0.02f * width;
  // the enlarged view sits in the upper right corner; if the observed spot
  // is under it, it moves to the left
  float left = width - side - margin;
  if (x > left - margin && y < side + 2.0f * margin) left = margin;
  float data[6] = {x, y, left, margin, side, zoom};

  WGPUQueue queue = wgpuDeviceGetQueue(m_device);
  wgpuQueueWriteBuffer(queue, m_uniform, 0, data, sizeof(data));

  WGPUTextureView view = wgpuTextureCreateView(target, nullptr);
  WGPURenderPassColorAttachment color = {};
  color.view = view;
  color.loadOp = WGPULoadOp_Clear;
  color.storeOp = WGPUStoreOp_Store;
  color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
  WGPURenderPassDescriptor passDesc = {};
  passDesc.colorAttachmentCount = 1;
  passDesc.colorAttachments = &color;

  WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(m_device, nullptr);
  WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);
  wgpuRenderPassEncoderSetPipeline(pass, m_pipeline);
  wgpuRenderPassEncoderSetBindGroup(pass, 0, m_bindGroup, 0, nullptr);
  wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
  wgpuRenderPassEncoderEnd(pass);
  wgpuRenderPassEncoderRelease(pass);
  WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
  wgpuCommandEncoderRelease(encoder);
  wgpuQueueSubmit(queue, 1, &cmd);
  wgpuCommandBufferRelease(cmd);
  wgpuQueueRelease(queue);
  wgpuTextureViewRelease(view);
}
