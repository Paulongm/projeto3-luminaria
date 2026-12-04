#ifndef LENS_H
#define LENS_H

#include <wgpu.h>
#include <memory>
#include <string>

class Lens;
using LensPtr = std::shared_ptr<Lens>;

// A screen-space magnifier, used to inspect the rendered pixels (e.g. the
// effect of MSAA). The scene is rendered into Frame(width, height); Draw
// then copies it to the target and adds an enlarged view of the pixels
// around a cursor position.
class Lens {
  WGPUDevice m_device;
  WGPUTextureFormat m_format;
  WGPURenderPipeline m_pipeline;
  WGPUBuffer m_uniform;
  WGPUTexture m_frame;
  WGPUBindGroup m_bindGroup;
  int m_width, m_height;
protected:
  Lens (WGPUDevice device, WGPUTextureFormat format, const std::string& wgslPath);
public:
  static LensPtr Make (WGPUDevice device, WGPUTextureFormat format, const std::string& wgslPath);
  virtual ~Lens ();

  // Offscreen texture of the given size to render the scene into.
  WGPUTexture Frame (int width, int height);
  // Shows the frame in `target`, magnifying around (x, y), in pixels.
  void Draw (WGPUTexture target, float x, float y, float zoom);
};

#endif
