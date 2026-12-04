// Passada do mapa de sombra: so profundidade, vista pela camera da luz.
struct Matrix {
  vertex: mat4x4<f32>,   // objeto -> mundo
}
@group(0) @binding(0) var<storage, read> matrix: array<Matrix>;

struct Global {
  projection: mat4x4<f32>,   // mundo -> NDC da luz (projecao * visao)
}
@group(1) @binding(0) var<uniform> global: Global;

@vertex
fn vs_main (@builtin(instance_index) instance_index: u32, @location(0) coord: vec3<f32>) -> @builtin(position) vec4<f32> {
  return global.projection * (matrix[instance_index].vertex * vec4<f32>(coord, 1.0));
}
