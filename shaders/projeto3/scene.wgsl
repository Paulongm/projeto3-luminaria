// Cena: Phong por fragmento no espaco do mundo, duas luzes pontuais (a do
// ambiente e a da lampada da luminaria, em cone) e sombras por shadow
// mapping com filtro PCF, uma mapa de profundidade para cada luz.
struct Matrix {
  vertex: mat4x4<f32>,   // objeto -> mundo
  normal: mat4x4<f32>,   // transposta da inversa de vertex
}
@group(1) @binding(0) var<storage, read> matrix: array<Matrix>;

struct Global {
  projection: mat4x4<f32>,     // mundo -> NDC (projecao * visao)
  camera_position: vec4<f32>,

  // luz do ambiente: pontual, fixa
  light_ambient: vec3<f32>,
  light_diffuse: vec3<f32>,
  light_specular: vec3<f32>,
  light_position: vec4<f32>,

  // luz da lampada: pontual restrita a um cone, presa a cabeca da luminaria
  lamp_position: vec4<f32>,
  lamp_direction: vec3<f32>,
  lamp_cos_cutoff: f32,
  lamp_color: vec3<f32>,
  lamp_exponent: f32,
  lamp_on: f32,

  // sombras: matriz M = B * Pluz * Vluz de cada luz e o raio do filtro PCF
  shadows_on: f32,
  pcf_radius: f32,
  shadow_matrix0: mat4x4<f32>,
  shadow_matrix1: mat4x4<f32>,
}
@group(0) @binding(0) var<uniform> global: Global;

struct Material {
  base_color: vec3<f32>,
  opacity: f32,
  specular_color: vec3<f32>,
  shininess: f32,
  emissive: f32,             // quanto o objeto brilha por conta propria
  checker_size: f32,         // > 0: xadrez no plano xz com esse lado
  checker_color: vec3<f32>,
}
@group(2) @binding(0) var<uniform> material: Material;

@group(3) @binding(0) var shadow_map0: texture_depth_2d;
@group(3) @binding(1) var shadow_map1: texture_depth_2d;
@group(3) @binding(2) var shadow_sampler: sampler_comparison;

struct VertexOutput {
  @builtin(position) clip_position: vec4<f32>,
  @location(0) world: vec3<f32>,
  @location(1) normal: vec3<f32>,
  @location(2) shadow0: vec4<f32>,   // no mapa da luz do ambiente, ainda com w
  @location(3) shadow1: vec4<f32>,   // no mapa da luz da lampada
}

@vertex
fn vs_main (@builtin(instance_index) instance_index: u32,
            @location(0) coord: vec3<f32>,
            @location(1) normal: vec3<f32>) -> VertexOutput {
  let m = matrix[instance_index];
  var out: VertexOutput;
  let p = m.vertex * vec4<f32>(coord, 1.0);
  out.world = p.xyz;
  out.normal = (m.normal * vec4<f32>(normal, 0.0)).xyz;
  out.shadow0 = global.shadow_matrix0 * p;
  out.shadow1 = global.shadow_matrix1 * p;
  out.clip_position = global.projection * p;
  return out;
}

// Fracao da luz que chega ao fragmento: 1 iluminado, 0 em sombra.
//   raio 0: um unico teste no texel mais proximo (sombra dura)
//   raio r: media de (2r+1)^2 testes em torno do ponto (PCF); cada
//   consulta de comparacao ja filtra 2x2 texels no hardware
fn visibility (map: texture_depth_2d, p: vec4<f32>) -> f32 {
  if (global.shadows_on < 0.5 || p.w <= 0.0) {
    return 1.0;
  }
  let q = p.xyz / p.w;                  // divisao por w
  let st = q.xy;
  if (st.x < 0.0 || st.x > 1.0 || st.y < 0.0 || st.y > 1.0 || q.z > 1.0) {
    return 1.0;                         // fora do mapa: a luz nao registrou nada
  }
  let size = vec2<f32>(textureDimensions(map));
  let r = i32(global.pcf_radius);
  if (r == 0) {
    let texel = clamp(vec2<i32>(st * size), vec2<i32>(0), vec2<i32>(size) - vec2<i32>(1));
    return select(0.0, 1.0, q.z <= textureLoad(map, texel, 0));
  }
  var sum = 0.0;
  for (var j = -r; j <= r; j++) {
    for (var i = -r; i <= r; i++) {
      let offset = vec2<f32>(f32(i), f32(j)) / size;
      sum += textureSampleCompareLevel(map, shadow_sampler, st + offset, q.z);
    }
  }
  return sum / f32((2 * r + 1) * (2 * r + 1));
}

@fragment
fn fs_main (in: VertexOutput, @builtin(front_facing) front_facing: bool) -> @location(0) vec4<f32> {
  var n = normalize(in.normal);
  if (!front_facing) {
    n = -n;                             // pecas abertas (a cupula) tem dois lados
  }
  let view = normalize(global.camera_position.xyz - in.world);

  var base = material.base_color;
  if (material.checker_size > 0.0) {
    let cell = floor(in.world.x / material.checker_size) + floor(in.world.z / material.checker_size);
    base = mix(base, material.checker_color, step(0.25, fract(cell * 0.5)));
  }

  // ambiente e brilho proprio nao dependem de sombra
  var color = base * global.light_ambient + base * material.emissive;

  // luz do ambiente
  let l0 = normalize(global.light_position.xyz - in.world);
  let ndotl0 = dot(n, l0);
  if (ndotl0 > 0.0) {
    let diffuse = base * global.light_diffuse * ndotl0;
    let specular = material.specular_color * global.light_specular *
                   pow(max(0.0, dot(reflect(-l0, n), view)), material.shininess);
    color += visibility(shadow_map0, in.shadow0) * (diffuse + specular);
  }

  // luz da lampada: kspot = max(c,0)^e dentro do cone (com a borda suavizada), 0 fora
  if (global.lamp_on > 0.5) {
    let toLight = global.lamp_position.xyz - in.world;
    let dist = length(toLight);
    let l1 = toLight / dist;
    let c = dot(-l1, normalize(global.lamp_direction));
    let ndotl1 = dot(n, l1);
    if (c >= global.lamp_cos_cutoff && ndotl1 > 0.0) {
      let falloff = 1.0 / (1.0 + (dist / 220.0) * (dist / 220.0));
      let edge = smoothstep(global.lamp_cos_cutoff, global.lamp_cos_cutoff + 0.025, c);
      let kspot = pow(max(c, 0.0), global.lamp_exponent) * falloff * edge;
      let diffuse = base * global.lamp_color * ndotl1;
      let specular = material.specular_color * global.lamp_color *
                     pow(max(0.0, dot(reflect(-l1, n), view)), material.shininess);
      color += visibility(shadow_map1, in.shadow1) * kspot * (diffuse + specular);
    }
  }

  return vec4<f32>(color, 1.0);
}
