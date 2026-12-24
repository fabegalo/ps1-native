#version 450
// Television, step 3: light that spreads inside the glass.
layout(set = 2, binding = 0) uniform sampler2D light;
layout(set = 3, binding = 0) uniform Glow { vec4 info; };      // rows
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() {
  vec3 sum = vec3(0.0); float total = 0.0;
  for (int y = -8; y <= 8; y++) for (int x = -8; x <= 8; x++) {
    float w = exp(-0.5 * float(x * x + y * y) / 7.0); vec2 p = uv + vec2(float(x) / 160.0, float(y) / 120.0); total += w;
    if (p.x > 0.0 && p.x < 1.0 && p.y > 0.0 && p.y < 1.0) sum += w * textureLod(light, vec2(p.x, p.y * info.x / 576.0), 0.0).rgb;
  }
  result = vec4(sum / total, 1.0);
}
