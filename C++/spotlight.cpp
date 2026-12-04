#include "spotlight.h"
#include "error.h"
#include <cmath>

SpotLight::SpotLight (float px, float py, float pz, float dx, float dy, float dz,
                      float angle, float exponent, const std::string& space)
  : Light(space)
{
  SetPosition(px, py, pz);
  SetDirection(dx, dy, dz);
  SetAngle(angle);
  SetExponent(exponent);
}

SpotLightPtr SpotLight::Make (float px, float py, float pz, float dx, float dy, float dz,
                              float angle, float exponent, const std::string& space)
{
  return SpotLightPtr(new SpotLight(px, py, pz, dx, dy, dz, angle, exponent, space));
}

void SpotLight::SetPosition (float x, float y, float z) { Set("light_position", Vec4{x, y, z, 1.0f}); }

void SpotLight::SetDirection (float x, float y, float z)
{
  if (Vec3Length(Vec3{x, y, z}) == 0.0f) Error::Fatal("SpotLight direction can't be the zero vector");
  Set("spot_direction", Vec3{x, y, z});
}

void SpotLight::SetAngle (float degrees)
{
  // the shader tests c >= cos(theta); beyond 90 degrees the cone would
  // no longer be a cone, and cos(theta) <= 0 would break max(c,0)^sexp
  if (degrees <= 0.0f || degrees >= 90.0f) Error::Fatal("SpotLight angle must be between 0 and 90 degrees");
  Set("spot_cos_cutoff", std::cos(Radians(degrees)));
}

void SpotLight::SetExponent (float exponent)
{
  if (exponent < 0.0f) Error::Fatal("SpotLight exponent can't be negative");
  Set("spot_exponent", exponent);
}

std::map<std::string, UniformValue> SpotLight::Map (const Mat4& matrix) const
{
  Vec4 position = std::get<Vec4>(Get("light_position", Vec4{0, 0, 0, 1}));
  Vec3 d = std::get<Vec3>(Get("spot_direction", Vec3{0, -1, 0}));
  // a direction is a vector (w=0): translation must not move it
  Vec4 mapped = Mat4MulVec4(matrix, Vec4{d.x, d.y, d.z, 0.0f});
  return {
    {"light_position", Mat4MulVec4(matrix, position)},
    {"spot_direction", Vec3Normalize(Vec3{mapped.x, mapped.y, mapped.z})},
  };
}
