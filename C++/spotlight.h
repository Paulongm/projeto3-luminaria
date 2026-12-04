#include <memory>
class SpotLight;
using SpotLightPtr = std::shared_ptr<SpotLight>;

#ifndef SPOTLIGHT_H
#define SPOTLIGHT_H

#include "light.h"

// Spot light: a point light that only lights a cone. Defined by a
// position (spos), a direction (sdir), an aperture angle (theta, in
// degrees, measured from the axis to the cone's edge) and a concentration
// exponent (sexp); color/ambient/diffuse/specular come from Light.
//
// The shader gets four fields of its "global" block: light_position
// (vec4, w=1), spot_direction (vec3, unit length), spot_cos_cutoff (f32,
// cos(theta)) and spot_exponent (f32). The spot coefficient itself,
// kspot = max(c,0)^sexp if c >= cos(theta) else 0 with c = -l.sdir, is
// evaluated per fragment in the shader.
class SpotLight : public Light {
protected:
  SpotLight (float px, float py, float pz, float dx, float dy, float dz,
             float angle, float exponent, const std::string& space);

public:
  static SpotLightPtr Make (float px, float py, float pz, float dx, float dy, float dz,
                            float angle, float exponent, const std::string& space = "world");
  void SetPosition (float x, float y, float z);
  void SetDirection (float x, float y, float z);
  void SetAngle (float degrees);
  void SetExponent (float exponent);
  std::map<std::string, UniformValue> Map (const Mat4& matrix) const override;
};

#endif
