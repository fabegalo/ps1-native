#version 450
// The light around bright things, in a small copy of the picture. First the bright parts are kept and made smaller, then they spread.
// The light ends at nothing and in a circle: where it stopped before that, a box would show around bright letters.
// Alpha is the brightness of a wider area, with nothing left out.
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 3, binding = 0) uniform Bloom { vec4 info; };        // 0 to keep and 1 to spread, step of the spreading
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() {
  vec4 sum = vec4(0.0); const vec2 cell = 1.0 / vec2(160.0, 120.0);
  if (info.x < 0.5) {
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
      vec3 c = textureLod(picture, uv + (vec2(float(x), float(y)) + 0.5 - 4.0) / 8.0 * cell, 0.0).rgb; c *= c;             // about linear light
      float most = max(c.r, max(c.g, c.b)); sum += vec4(c * smoothstep(0.35, 0.9, most), dot(c, vec3(0.2126, 0.7152, 0.0722)));
    }
    result = sum / 64.0; return;
  }
  float total = 0.0, wide = 0.0;
  for (int y = -8; y <= 8; y++) for (int x = -8; x <= 8; x++) { float r = float(x * x + y * y), end = max(1.0 - r / 81.0, 0.0), w = (exp(-r / 6.0) + 0.12 * exp(-r / 40.0)) * end * end; vec4 c = textureLod(picture, clamp(uv + vec2(float(x), float(y)) * info.yz, 0.5 * cell, 1.0 - 0.5 * cell), 0.0); sum += w * c; total += w; wide += c.a; }
  result = vec4(sum.rgb / total, wide / 289.0);
}
