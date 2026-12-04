// Lupa: copia o quadro para a tela e, num quadro no canto superior direito,
// amplia os pixels ao redor do cursor. Sem filtragem (textureLoad): cada
// pixel renderizado vira um bloco, e o serrilhado fica visivel.
struct Lens {
  cursor: vec2<f32>,     // pixel observado
  corner: vec2<f32>,     // canto superior esquerdo do quadro ampliado
  side: f32,             // lado do quadro, em pixels
  zoom: f32,
}
@group(0) @binding(0) var frame: texture_2d<f32>;
@group(0) @binding(1) var<uniform> lens: Lens;

@vertex
fn vs_main (@builtin(vertex_index) i: u32) -> @builtin(position) vec4<f32> {
  // um triangulo que cobre a tela inteira
  let p = vec2<f32>(f32((i << 1u) & 2u), f32(i & 2u));
  return vec4<f32>(p * 2.0 - 1.0, 0.0, 1.0);
}

fn pixel (p: vec2<f32>) -> vec4<f32> {
  let size = vec2<i32>(textureDimensions(frame));
  return textureLoad(frame, clamp(vec2<i32>(floor(p)), vec2<i32>(0), size - vec2<i32>(1)), 0);
}

@fragment
fn fs_main (@builtin(position) position: vec4<f32>) -> @location(0) vec4<f32> {
  let p = position.xy;
  let white = vec4<f32>(1.0, 1.0, 1.0, 1.0);
  let inside = p - lens.corner;
  if (all(inside >= vec2<f32>(0.0)) && all(inside < vec2<f32>(lens.side))) {
    if (any(inside < vec2<f32>(3.0)) || any(inside > vec2<f32>(lens.side - 3.0))) {
      return white;      // moldura
    }
    return pixel(lens.cursor + (inside - vec2<f32>(lens.side * 0.5)) / lens.zoom);
  }
  // contorno da regiao observada, em volta do cursor
  let d = abs(p - lens.cursor);
  let half = lens.side * 0.5 / lens.zoom;
  if (max(d.x, d.y) >= half + 1.0 && max(d.x, d.y) < half + 3.0) {
    return white;
  }
  return pixel(p);
}
