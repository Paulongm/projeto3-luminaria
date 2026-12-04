// Projeto 3: a luminaria saltando num palco com objetos simples.
// Base: MSAA 4x. Tecnicas: nova animacao da luminaria e shadow mapping
// com filtro PCF. Rode com --bench para medir o tempo por quadro.
#include <GLFW/glfw3.h>

#include "wgpucontext.h"
#include "algorithm.h"
#include "arcball.h"
#include "camera3d.h"
#include "cube.h"
#include "error.h"
#include "lens.h"
#include "node.h"
#include "phongmaterial.h"
#include "pipeline.h"
#include "pointlight.h"
#include "sampler.h"
#include "scene.h"
#include "shader.h"
#include "sphere.h"
#include "spotlight.h"
#include "texdepth.h"
#include "textureset.h"
#include "transform.h"
#include "luxor/luxor.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

// what can be switched at run time
struct Settings {
  bool msaa = true;       // 4 samples per pixel (M)
  bool shadows = true;    // (H)
  int pcf = 2;            // PCF radius: 0 = hard, 1 = 3x3, 2 = 5x5, 3 = 7x7 (P)
  bool bias = true;       // depth bias in the shadow pass (I)
  int map = 0;            // shadow map resolution: 0 = 2048, 1 = 512 (T)
  bool lamp = true;       // the light of the lamp's bulb (L)
  bool lens = false;      // magnifier around the mouse cursor (V)
};

const int MAP_SIZE[2] = {2048, 512};
const float LENS_ZOOM = 8.0f;
const double CLEAR[3] = {0.015, 0.020, 0.035};

const float MAIN_LIGHT[3] = {150.0f, 320.0f, 170.0f};
const float LAMP_APERTURE = 26.0f;     // half-angle of the bulb's cone, degrees

// Render targets that depend on the output size.
struct Targets {
  int width = 0, height = 0;
  WGPUTexture msaaColor = nullptr, msaaDepth = nullptr, depth = nullptr;
  WGPUTextureView msaaColorView = nullptr, msaaDepthView = nullptr, depthView = nullptr;
};

struct App {
  WgpuContextPtr ctx;
  AlgorithmPtr algorithm;
  ScenePtr scene;
  NodePtr root, content;
  NodePtr mapNode[2];                    // carry the shadow textures of each resolution
  Camera3DPtr camera, lightCamera, lampCamera;
  ArcballPtr arcball;
  ShaderPtr shader;
  PipelinePtr pipeline1x, pipeline4x, shadowPipeline, shadowNoBiasPipeline;
  LuxorPtr luxor;
  SpotLightPtr lampSpot;
  TexDepthPtr shadowMap[2][2];           // [resolution][light]
  Targets targets;
  LensPtr magnifier;
  float lensX = 0.0f, lensY = 0.0f;      // observed pixel (framebuffer, y down)
  Settings settings;
  int activeMap = 0;
} app;

// ---------------------------------------------------------------- scene

PhongMaterialPtr MakeMaterial (float r, float g, float b, float spec = 0.3f, float shininess = 32.0f)
{
  PhongMaterialPtr m = PhongMaterial::Make(r, g, b);
  m->SetSpecular(spec, spec, spec);
  m->SetShininess(shininess);
  return m;
}

// A cube spans x,z in [-0.5,0.5] and y in [0,1]: (x,y,z) is the center of its base.
NodePtr Box (ShapePtr cube, PhongMaterialPtr mat, float x, float y, float z,
             float sx, float sy, float sz, float yaw = 0.0f)
{
  TransformPtr t = Transform::Make();
  t->Translate(x, y, z);
  t->Rotate(yaw, 0.0f, 1.0f, 0.0f);
  t->Scale(sx, sy, sz);
  return Node::Make(t, {mat}, {cube});
}

// Sphere of radius r centered at (x,y,z).
NodePtr Ball (ShapePtr sphere, PhongMaterialPtr mat, float x, float y, float z, float r)
{
  TransformPtr t = Transform::Make();
  t->Translate(x, y, z);
  t->Scale(r, r, r);
  return Node::Make(t, {mat}, {sphere});
}

NodePtr BuildStage (WGPUDevice device, std::vector<PhongMaterialPtr>& materials)
{
  CubePtr cube = Cube::Make(device);
  SpherePtr sphere = Sphere::Make(device, 48, 48);
  auto keep = [&] (PhongMaterialPtr m) { materials.push_back(m); return m; };

  PhongMaterialPtr floor = keep(MakeMaterial(0.55f, 0.52f, 0.47f, 0.05f, 8.0f));
  floor->Set("checker_size", 40.0f);
  floor->Set("checker_color", Vec3{0.30f, 0.30f, 0.33f});
  PhongMaterialPtr blue = keep(MakeMaterial(0.06f, 0.18f, 0.70f));
  PhongMaterialPtr yellow = keep(MakeMaterial(0.85f, 0.55f, 0.03f));
  PhongMaterialPtr green = keep(MakeMaterial(0.10f, 0.55f, 0.15f, 0.7f, 64.0f));
  PhongMaterialPtr orange = keep(MakeMaterial(0.90f, 0.25f, 0.02f, 0.7f, 64.0f));
  PhongMaterialPtr teal = keep(MakeMaterial(0.02f, 0.45f, 0.50f, 0.7f, 64.0f));
  PhongMaterialPtr stone = keep(MakeMaterial(0.35f, 0.35f, 0.38f, 0.1f, 16.0f));
  PhongMaterialPtr purple = keep(MakeMaterial(0.30f, 0.07f, 0.55f, 0.7f, 64.0f));
  PhongMaterialPtr pink = keep(MakeMaterial(0.80f, 0.12f, 0.35f));
  PhongMaterialPtr wood = keep(MakeMaterial(0.62f, 0.40f, 0.18f, 0.1f, 16.0f));

  NodePtr stage = Node::Make();
  stage->AddNode(Box(cube, floor, 0.0f, -4.0f, 0.0f, 520.0f, 4.0f, 520.0f));

  // a tower of toy blocks
  stage->AddNode(Box(cube, blue, -125.0f, 0.0f, 20.0f, 42.0f, 42.0f, 42.0f, 10.0f));
  stage->AddNode(Box(cube, yellow, -125.0f, 42.0f, 20.0f, 30.0f, 30.0f, 30.0f, 40.0f));
  stage->AddNode(Ball(sphere, green, -125.0f, 86.0f, 20.0f, 14.0f));

  stage->AddNode(Ball(sphere, orange, 118.0f, 23.0f, -35.0f, 23.0f));
  stage->AddNode(Ball(sphere, teal, 122.0f, 10.0f, 38.0f, 10.0f));

  stage->AddNode(Box(cube, stone, 112.0f, 0.0f, 108.0f, 34.0f, 18.0f, 34.0f, 25.0f));
  stage->AddNode(Ball(sphere, purple, 112.0f, 31.0f, 108.0f, 13.0f));
  stage->AddNode(Box(cube, pink, -100.0f, 0.0f, 130.0f, 22.0f, 22.0f, 22.0f, 55.0f));

  // a fence at the back: thin geometry, where aliasing shows the most
  for (int i = 0; i <= 18; i++)
    stage->AddNode(Box(cube, wood, -171.0f + 19.0f * i, 0.0f, -178.0f, 2.2f, 38.0f, 2.2f));
  stage->AddNode(Box(cube, wood, 0.0f, 30.0f, -178.0f, 348.0f, 2.2f, 2.2f));
  stage->AddNode(Box(cube, wood, 0.0f, 14.0f, -178.0f, 348.0f, 2.2f, 2.2f));
  return stage;
}

void SetLampMaterial ()
{
  // materials[1] of the lamp is the bulb: it glows only while the light is on
  PhongMaterialPtr bulb = app.luxor->GetMaterials()[1];
  bulb->Set("emissive", app.settings.lamp ? 0.85f : 0.0f);
}

void Initialize ()
{
  WGPUDevice device = app.ctx->GetDevice();
  app.algorithm = Algorithm::Make(device);
  app.magnifier = Lens::Make(device, app.ctx->GetSurfaceFormat(), "../shaders/projeto3/lens.wgsl");

  app.camera = Camera3D::Make(225.0f, 215.0f, 325.0f);
  app.camera->SetCenter(0.0f, 28.0f, 0.0f);
  app.camera->SetAngle(40.0f);
  app.camera->SetZPlanes(10.0f, 2000.0f);
  app.arcball = app.camera->CreateArcball();

  // cameras of the two lights, used to render their shadow maps
  app.lightCamera = Camera3D::Make(MAIN_LIGHT[0], MAIN_LIGHT[1], MAIN_LIGHT[2]);
  app.lightCamera->SetCenter(0.0f, 0.0f, 0.0f);
  app.lightCamera->SetAngle(74.0f);
  app.lightCamera->SetZPlanes(150.0f, 750.0f);
  app.lampCamera = Camera3D::Make(0.0f, 1.0f, 0.0f);
  app.lampCamera->SetAngle(2.0f * LAMP_APERTURE + 6.0f);
  app.lampCamera->SetZPlanes(7.0f, 600.0f);

  PointLightPtr light = PointLight::Make(MAIN_LIGHT[0], MAIN_LIGHT[1], MAIN_LIGHT[2], "world");
  light->SetAmbient(0.16f, 0.17f, 0.22f);
  light->SetDiffuse(0.72f, 0.72f, 0.78f);
  light->SetSpecular(0.5f, 0.5f, 0.5f);

  // --- scene: stage and lamp ---
  std::vector<PhongMaterialPtr> materials;
  app.content = BuildStage(device, materials);
  app.luxor = Luxor::Make(device);
  app.content->AddNode(app.luxor->GetNode());
  for (const PhongMaterialPtr& m : app.luxor->GetMaterials())
    materials.push_back(m);
  SetLampMaterial();

  // the bulb's light lives in the lamp's own coordinates: a point light
  // restricted to a cone that looks forward and down from the head
  app.lampSpot = SpotLight::Make(0.0f, 0.0f, 0.0f, 0.0f, -0.55f, 1.0f, LAMP_APERTURE, 4.0f, "local");
  app.lampSpot->SetReference(app.luxor->GetLightNode());

  // --- scene shader and its two pipelines (the sample count is pipeline state) ---
  app.shader = Shader::Make(device, "../shaders/projeto3/scene.wgsl", light, "world");
  VertexBufferSpec coordBuf, normalBuf;
  coordBuf.arrayStride = 3 * 4;
  coordBuf.attributes.push_back({std::string("coord"), std::nullopt, WGPUVertexFormat_Float32x3, 0});
  normalBuf.arrayStride = 3 * 4;
  normalBuf.attributes.push_back({std::string("normal"), std::nullopt, WGPUVertexFormat_Float32x3, 0});
  app.shader->SetVertexBuffers({coordBuf, normalBuf});

  PipelineDesc desc;
  WGPUPrimitiveState primitive = {};
  primitive.cullMode = WGPUCullMode_None;
  desc.primitive = primitive;
  app.pipeline1x = Pipeline::Make(app.shader, app.ctx->GetSurfaceFormat(), desc);
  WGPUMultisampleState multisample = {};
  multisample.count = 4;
  multisample.mask = 0xFFFFFFFF;
  desc.multisample = multisample;
  app.pipeline4x = Pipeline::Make(app.shader, app.ctx->GetSurfaceFormat(), desc);

  // --- shadow pass: depth only, with and without bias ---
  ShaderPtr shadowShader = Shader::Make(device, "../shaders/projeto3/shadow.wgsl", nullptr, "world");
  shadowShader->SetVertexBuffers({coordBuf});
  PipelineDesc shadowDesc;
  shadowDesc.primitive = primitive;
  shadowDesc.depthStencilMode = DepthStencilMode::Explicit;
  WGPUDepthStencilState ds = {};
  ds.format = WGPUTextureFormat_Depth32Float;
  ds.depthWriteEnabled = WGPUOptionalBool_True;
  ds.depthCompare = WGPUCompareFunction_Less;
  ds.stencilReadMask = 0xFFFFFFFF;
  ds.stencilWriteMask = 0xFFFFFFFF;
  shadowDesc.depthStencil = ds;
  app.shadowNoBiasPipeline = Pipeline::Make(shadowShader, std::nullopt, shadowDesc);
  // the slope term covers the PCF kernel (a few texels around the point);
  // the constant one is in steps of the float depth format
  ds.depthBias = 4000;
  ds.depthBiasSlopeScale = 4.0f;
  shadowDesc.depthStencil = ds;
  app.shadowPipeline = Pipeline::Make(shadowShader, std::nullopt, shadowDesc);

  // --- shadow maps: one per light, in two resolutions ---
  static SamplerPtr compare = Sampler::Make(device, "shadow_sampler",
      WGPUAddressMode_ClampToEdge, WGPUAddressMode_ClampToEdge,
      WGPUFilterMode_Linear, WGPUFilterMode_Linear, WGPUMipmapFilterMode_Nearest,
      WGPUCompareFunction_LessEqual);
  TextureSetPtr sets[2];
  for (int r = 0; r < 2; r++) {
    app.shadowMap[r][0] = TexDepth::Make(device, "shadow_map0", MAP_SIZE[r], MAP_SIZE[r]);
    app.shadowMap[r][1] = TexDepth::Make(device, "shadow_map1", MAP_SIZE[r], MAP_SIZE[r]);
    sets[r] = TextureSet::Make({app.shadowMap[r][0].get(), app.shadowMap[r][1].get(), compare.get()});
    app.shader->AddTextureSet(sets[r].get());
    app.mapNode[r] = Node::Make({sets[r]});
  }
  for (const PhongMaterialPtr& m : materials)
    app.shader->AddMaterial(m.get());

  app.mapNode[0]->AddNode(app.content);
  app.root = Node::Make(app.pipeline4x, {app.mapNode[0]});
  app.scene = Scene::Make(app.root);
  app.scene->AddEngine(app.luxor->GetEngine());
}

// the resolution of the shadow maps is chosen by which node holds the scene
void SelectShadowMap (int resolution)
{
  if (resolution == app.activeMap) return;
  app.mapNode[app.activeMap]->RemoveNode(app.content);
  app.root->RemoveNode(app.mapNode[app.activeMap]);
  app.mapNode[resolution]->AddNode(app.content);
  app.root->AddNode(app.mapNode[resolution]);
  app.activeMap = resolution;
}

// ---------------------------------------------------------------- frame

WGPUTexture CreateTarget (WGPUTextureFormat format, int width, int height, int samples)
{
  WGPUTextureDescriptor d = {};
  d.usage = WGPUTextureUsage_RenderAttachment;
  d.dimension = WGPUTextureDimension_2D;
  d.size = {(uint32_t) width, (uint32_t) height, 1};
  d.format = format;
  d.mipLevelCount = 1;
  d.sampleCount = (uint32_t) samples;
  return wgpuDeviceCreateTexture(app.ctx->GetDevice(), &d);
}

void EnsureTargets (int width, int height)
{
  Targets& t = app.targets;
  if (t.width == width && t.height == height) return;
  if (t.msaaColor) {
    wgpuTextureViewRelease(t.msaaColorView);
    wgpuTextureViewRelease(t.msaaDepthView);
    wgpuTextureViewRelease(t.depthView);
    wgpuTextureRelease(t.msaaColor);
    wgpuTextureRelease(t.msaaDepth);
    wgpuTextureRelease(t.depth);
  }
  t.width = width;
  t.height = height;
  t.msaaColor = CreateTarget(app.ctx->GetSurfaceFormat(), width, height, 4);
  t.msaaDepth = CreateTarget(WGPUTextureFormat_Depth24Plus, width, height, 4);
  t.depth = CreateTarget(WGPUTextureFormat_Depth24Plus, width, height, 1);
  t.msaaColorView = wgpuTextureCreateView(t.msaaColor, nullptr);
  t.msaaDepthView = wgpuTextureCreateView(t.msaaDepth, nullptr);
  t.depthView = wgpuTextureCreateView(t.depth, nullptr);
}

WGPURenderPassDepthStencilAttachment DepthAttachment (WGPUTextureView view)
{
  WGPURenderPassDepthStencilAttachment a = {};
  a.view = view;
  a.depthClearValue = 1.0f;
  a.depthLoadOp = WGPULoadOp_Clear;
  a.depthStoreOp = WGPUStoreOp_Store;
  return a;
}

// M = B * P * V: world -> shadow map (st in [0,1], t growing down; z = depth)
Mat4 ShadowMatrix (const Camera3DPtr& lightCamera)
{
  Mat4 bias = Mat4Multiply(Mat4Translation(Vec3{0.5f, 0.5f, 0.0f}), Mat4Scaling(Vec3{0.5f, -0.5f, 1.0f}));
  return Mat4Multiply(bias, Mat4Multiply(lightCamera->GetProjMatrix({1, 1}), lightCamera->GetViewMatrix()));
}

// Renders one frame into `output`: two shadow passes and the scene pass.
void RenderFrame (WGPUTexture output)
{
  const Settings& s = app.settings;
  // with the magnifier on, the scene goes to an offscreen frame first
  WGPUTexture target = s.lens ? app.magnifier->Frame((int) wgpuTextureGetWidth(output), (int) wgpuTextureGetHeight(output))
                              : output;
  int width = (int) wgpuTextureGetWidth(target), height = (int) wgpuTextureGetHeight(target);
  EnsureTargets(width, height);
  SelectShadowMap(s.map);

  // where the bulb is now, and where its cone points
  Mat4 model = app.lampSpot->GetReference()->GetModelMatrix();
  auto mapped = app.lampSpot->Map(model);
  Vec4 position = std::get<Vec4>(mapped.at("light_position"));
  Vec3 direction = std::get<Vec3>(mapped.at("spot_direction"));
  app.lampCamera->SetEye(position.x, position.y, position.z);
  app.lampCamera->SetCenter(position.x + 100.0f * direction.x, position.y + 100.0f * direction.y,
                            position.z + 100.0f * direction.z);

  app.shader->SetValue("lamp_position", position);
  app.shader->SetValue("lamp_direction", direction);
  app.shader->SetValue("lamp_cos_cutoff", std::get<float>(app.lampSpot->Get("spot_cos_cutoff", 0.0f)));
  app.shader->SetValue("lamp_exponent", std::get<float>(app.lampSpot->Get("spot_exponent", 1.0f)));
  app.shader->SetValue("lamp_color", Vec3{1.35f, 1.05f, 0.55f});
  app.shader->SetValue("lamp_on", s.lamp ? 1.0f : 0.0f);
  app.shader->SetValue("shadows_on", s.shadows ? 1.0f : 0.0f);
  app.shader->SetValue("pcf_radius", (float) s.pcf);
  app.shader->SetValue("shadow_matrix0", ShadowMatrix(app.lightCamera));
  app.shader->SetValue("shadow_matrix1", ShadowMatrix(app.lampCamera));

  if (s.shadows) {
    app.root->SetPipeline(s.bias ? app.shadowPipeline : app.shadowNoBiasPipeline);
    const Camera3DPtr lights[2] = {app.lightCamera, app.lampCamera};
    for (int i = 0; i < 2; i++) {
      if (i == 1 && !s.lamp) continue;
      Framebuffer fb;
      fb.depthStencilAttachment = DepthAttachment(app.shadowMap[s.map][i]->GetView());
      app.algorithm->RenderPass(fb, app.scene, lights[i], {MAP_SIZE[s.map], MAP_SIZE[s.map]});
    }
  }

  // scene pass: with MSAA, draw into the 4-sample texture and let the
  // render pass resolve it into the target
  app.root->SetPipeline(s.msaa ? app.pipeline4x : app.pipeline1x);
  WGPUTextureView targetView = wgpuTextureCreateView(target, nullptr);
  WGPURenderPassColorAttachment color = {};
  color.view = s.msaa ? app.targets.msaaColorView : targetView;
  color.resolveTarget = s.msaa ? targetView : nullptr;
  color.loadOp = WGPULoadOp_Clear;
  color.storeOp = s.msaa ? WGPUStoreOp_Discard : WGPUStoreOp_Store;
  color.clearValue = {CLEAR[0], CLEAR[1], CLEAR[2], 1.0};
  color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
  Framebuffer fb;
  fb.colorAttachments.push_back(color);
  fb.depthStencilAttachment = DepthAttachment(s.msaa ? app.targets.msaaDepthView : app.targets.depthView);
  app.algorithm->RenderPass(fb, app.scene, app.camera, {width, height});
  wgpuTextureViewRelease(targetView);
  if (s.lens) app.magnifier->Draw(output, app.lensX, app.lensY, LENS_ZOOM);
}

// ---------------------------------------------------------------- interaction

std::string Describe (const Settings& s)
{
  static const char* kernel[] = {"dura (1 teste)", "PCF 3x3", "PCF 5x5", "PCF 7x7"};
  std::string out = std::string("MSAA ") + (s.msaa ? "4x" : "desligado");
  out += std::string(" | sombra: ") + (s.shadows ? kernel[s.pcf] : "desligada");
  out += std::string(" | mapa ") + std::to_string(MAP_SIZE[s.map]);
  out += std::string(" | bias ") + (s.bias ? "ligado" : "desligado");
  out += std::string(" | lampada ") + (s.lamp ? "acesa" : "apagada");
  if (s.lens) out += " | lupa 8x";
  return out;
}

void ShowSettings (GLFWwindow* window)
{
  std::string text = Describe(app.settings);
  printf("%s\n", text.c_str());
  glfwSetWindowTitle(window, ("Projeto 3 | " + text).c_str());
}

void Report (bool accepted, const char* what)
{
  if (!accepted)
    printf("%s: recusado (animacao em curso, pose errada ou fim do palco; R reinicia)\n", what);
}

void Keyboard (GLFWwindow* window, int key, int scancode, int action, int mods)
{
  (void) scancode; (void) mods;
  if (action != GLFW_PRESS) return;
  LuxorEnginePtr lamp = app.luxor->GetEngine();
  Settings& s = app.settings;
  switch (key) {
    case GLFW_KEY_Q: glfwSetWindowShouldClose(window, GLFW_TRUE); return;
    // lamp
    case GLFW_KEY_DOWN:  Report(lamp->StandDown(), "abaixar"); return;
    case GLFW_KEY_UP:    Report(lamp->StandUp(), "levantar"); return;
    case GLFW_KEY_RIGHT: Report(lamp->JumpForward(), "pulo para a frente"); return;
    case GLFW_KEY_LEFT:  Report(lamp->JumpBackward(), "pulo para tras"); return;
    case GLFW_KEY_A:     Report(lamp->TurnHead(25.0f), "virar a cabeca"); return;
    case GLFW_KEY_D:     Report(lamp->TurnHead(-25.0f), "virar a cabeca"); return;
    case GLFW_KEY_G:     Report(lamp->JumpToGaze(), "salto na direcao do olhar"); return;
    case GLFW_KEY_S:     Report(lamp->Somersault(), "salto mortal"); return;
    case GLFW_KEY_R:     lamp->Reset(); return;
    // rendering
    case GLFW_KEY_M: s.msaa = !s.msaa; break;
    case GLFW_KEY_H: s.shadows = !s.shadows; break;
    case GLFW_KEY_P: s.pcf = (s.pcf + 1) % 4; break;
    case GLFW_KEY_I: s.bias = !s.bias; break;
    case GLFW_KEY_T: s.map = 1 - s.map; break;
    case GLFW_KEY_L: s.lamp = !s.lamp; SetLampMaterial(); break;
    case GLFW_KEY_V: s.lens = !s.lens; break;
    default: return;
  }
  ShowSettings(window);
}

// Mouse position in framebuffer pixels, y up (retina)
void ToFramebuffer (GLFWwindow* win, double& x, double& y, int& fbw, int& fbh)
{
  int wnw, wnh;
  glfwGetWindowSize(win, &wnw, &wnh);
  glfwGetFramebufferSize(win, &fbw, &fbh);
  x = x * fbw / wnw;
  y = (wnh - y) * fbh / wnh;
}

void CursorMove (GLFWwindow* win, double x, double y)
{
  int fbw, fbh;
  ToFramebuffer(win, x, y, fbw, fbh);
  app.arcball->AccumulateMouseMotion((float) x, (float) y, (float) fbw, (float) fbh);
}

// the first position after the button goes down only anchors the drag
void CursorAnchor (GLFWwindow* win, double x, double y)
{
  int fbw, fbh;
  ToFramebuffer(win, x, y, fbw, fbh);
  app.arcball->InitMouseMotion((float) x, (float) y);
  glfwSetCursorPosCallback(win, CursorMove);
}

void MouseButton (GLFWwindow* win, int button, int action, int mods)
{
  (void) button; (void) mods;
  glfwSetCursorPosCallback(win, action == GLFW_PRESS ? CursorAnchor : nullptr);
}

// scroll: zoom, by narrowing or widening the camera's field of view
void Scroll (GLFWwindow* win, double dx, double dy)
{
  (void) win; (void) dx;
  float angle = app.camera->GetAngle() * (1.0f - 0.05f * (float) dy);
  app.camera->SetAngle(std::fmin(std::fmax(angle, 5.0f), 65.0f));
}

void Resize (GLFWwindow* win, int width, int height)
{
  (void) win;
  if (width > 0 && height > 0) app.ctx->Configure(width, height);
}

void GlfwError (int code, const char* message)
{
  printf("GLFW error %d: %s\n", code, message);
}

// ---------------------------------------------------------------- benchmark

// Mean time per frame, offscreen (no vsync): renders many frames and waits
// for the GPU to finish them all.
double MeasureFrameTime (WGPUTexture target, int frames)
{
  WGPUDevice device = app.ctx->GetDevice();
  for (int i = 0; i < 30; i++) RenderFrame(target);
  wgpuDevicePoll(device, true, nullptr);
  auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < frames; i++) RenderFrame(target);
  wgpuDevicePoll(device, true, nullptr);
  std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - start;
  return elapsed.count() / frames;
}

void Benchmark ()
{
  const int W = 2560, H = 1600, FRAMES = 400;
  WGPUTexture target = CreateTarget(app.ctx->GetSurfaceFormat(), W, H, 1);
  app.luxor->GetEngine()->StandDown();
  app.scene->Update(1.0f);

  struct Case { const char* name; bool msaa, shadows; int pcf, map; };
  const Case cases[] = {
    {"sem MSAA, sem sombra",        false, false, 0, 0},
    {"MSAA 4x, sem sombra",         true,  false, 0, 0},
    {"sem MSAA, sombra dura 2048",  false, true,  0, 0},
    {"sem MSAA, PCF 3x3 2048",      false, true,  1, 0},
    {"sem MSAA, PCF 5x5 2048",      false, true,  2, 0},
    {"sem MSAA, PCF 7x7 2048",      false, true,  3, 0},
    {"MSAA 4x, sombra dura 2048",   true,  true,  0, 0},
    {"MSAA 4x, PCF 5x5 2048",       true,  true,  2, 0},
    {"MSAA 4x, PCF 7x7 2048",       true,  true,  3, 0},
    {"MSAA 4x, PCF 5x5 512",        true,  true,  2, 1},
  };
  printf("alvo %dx%d, %d quadros por caso, 3 repeticoes (menor media)\n", W, H, FRAMES);
  for (const Case& c : cases) {
    app.settings = Settings{c.msaa, c.shadows, c.pcf, true, c.map, true};
    double best = 1e9;
    for (int rep = 0; rep < 3; rep++) best = std::fmin(best, MeasureFrameTime(target, FRAMES));
    printf("%-30s %7.3f ms/quadro  %7.1f quadros/s\n", c.name, best, 1000.0 / best);
    fflush(stdout);
  }
  wgpuTextureRelease(target);
}

} // namespace

int main (int argc, char** argv)
{
  bool bench = argc > 1 && std::strcmp(argv[1], "--bench") == 0;

  glfwSetErrorCallback(GlfwError);
  if (!glfwInit()) Error::Fatal("failed to initialize GLFW");
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
#ifdef __APPLE__
  glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_TRUE);
#endif
  if (bench) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

  GLFWwindow* win = glfwCreateWindow(1100, 720, "Projeto 3", nullptr, nullptr);
  assert(win);
  int fbw, fbh;
  glfwGetFramebufferSize(win, &fbw, &fbh);
  app.ctx = WgpuContext::Make(win, fbw, fbh);
  Initialize();

  if (bench) {
    Benchmark();
  } else {
    glfwSetFramebufferSizeCallback(win, Resize);
    glfwSetKeyCallback(win, Keyboard);
    glfwSetMouseButtonCallback(win, MouseButton);
    glfwSetScrollCallback(win, Scroll);
    ShowSettings(win);

    double last = glfwGetTime();
    while (!glfwWindowShouldClose(win)) {
      double now = glfwGetTime();
      // a long stall (window being dragged) must not skip a whole jump
      app.scene->Update((float) std::fmin(now - last, 0.1));
      last = now;
      if (app.settings.lens) {
        double x, y;
        int fbw2, fbh2;
        glfwGetCursorPos(win, &x, &y);
        ToFramebuffer(win, x, y, fbw2, fbh2);
        app.lensX = (float) std::fmin(std::fmax(x, 0.0), (double) fbw2);
        app.lensY = (float) std::fmin(std::fmax(fbh2 - y, 0.0), (double) fbh2);   // y down, like the pixels
      }
      WGPUSurfaceTexture surface = app.ctx->GetCurrentTexture();
      if (surface.status == WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal ||
          surface.status == WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        RenderFrame(surface.texture);
        app.ctx->Present();
        wgpuTextureRelease(surface.texture);
      }
      glfwPollEvents();
    }
  }

  glfwDestroyWindow(win);
  glfwTerminate();
  return 0;
}
