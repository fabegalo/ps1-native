#version 450
// Television, step 2: separates brightness and colour as a set without a comb filter does, and turns voltage into light.
layout(set = 2, binding = 0) uniform sampler2D signal;
layout(set = 3, binding = 0) uniform Receiver {
  vec4 info;      // rows, unused, cable, rows between two lines of a field
  vec4 wave;      // as in signal.frag
  vec4 soft;      // softness of brightness and of colour in samples, share of the subcarrier that the brightness softness leaves
};
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;

vec3 sent(int x, int row) { return x < 0 || x > 1023 || row < 0 ? vec3(0.0) : texelFetch(signal, ivec2(x, row), 0).rgb; }
float turn(int x, int line) { return 6.28318531 * fract(float(x) * wave.x + fract(float(line) * wave.y + wave.z)); }
float side(int line) { return info.z > 1.5 && (line & 1) == 1 ? -1.0 : 1.0; }
vec2 colour(int x, int row) {
  int reach = min(24, int(ceil(soft.y * 2.6))), line = row / int(info.w); vec2 sum = vec2(0.0); float total = 0.0;
  for (int k = -reach; k <= reach; k++) { float w = exp(-0.5 * float(k * k) / (soft.y * soft.y)), a = turn(x + k, line); total += w; sum += w * sent(x + k, row).r * vec2(sin(a), side(line) * cos(a)); }
  return 2.0 * sum / total;
}

void main() {
  ivec2 at = ivec2(uv * vec2(1024.0, info.x)); vec3 plain = vec3(0.0); float total = 0.0;
  for (int k = -4; k <= 4; k++) { float w = exp(-0.5 * float(k * k) / (soft.x * soft.x)); total += w; plain += w * sent(at.x + k, at.y); }
  plain /= total;
  if (info.z > 0.5) {
    int line = at.y / int(info.w); vec2 c = colour(at.x, at.y); float a = turn(at.x, line), y = plain.r - soft.z * (c.x * sin(a) + side(line) * c.y * cos(a));
    if (info.z > 1.5 && line > 0) c = 0.5 * (c + colour(at.x, at.y - int(info.w)));        // PAL sets average the colour of two lines
    plain = vec3(y + 1.140 * c.y, y - 0.395 * c.x - 0.581 * c.y, y + 2.033 * c.x);
  }
  result = vec4(pow(clamp(plain, 0.0, 1.1), vec3(2.4)), 1.0);
}
