#version 450
// Television, step 4: the beam draws every line, wider where it is brighter, on the coloured stripes of a curved tube.
layout(set = 2, binding = 0) uniform sampler2D light;
layout(set = 2, binding = 1) uniform sampler2D glow;
layout(set = 3, binding = 0) uniform Tube {
  vec4 info;      // rows of the picture, lines of a field, field on the screen (0 first, 1 second, -1 no interlacing), output pixels of a group of stripes
  vec4 view;      // output size, share of the light that spreads, curvature
};
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;

vec3 beam(vec2 at, float field, float pixel) {
  float lines = info.y, y = at.y * lines - 0.5 - (field < 0.0 ? 0.0 : field * 0.5 - 0.25), first = floor(y); vec3 sum = vec3(0.0);
  float step = info.x / lines;
  for (int k = -1; k <= 2; k++) {
    float line = first + float(k); if (line < 0.0 || line >= lines) continue;
    float row = step > 1.5 ? line * 2.0 + max(field, 0.0) : line, d = y - line;
    vec3 c = textureLod(light, vec2(at.x, (row + 0.5) / 576.0), 0.0).rgb, wide = mix(vec3(0.20), vec3(0.38), sqrt(min(c, 1.0)));
    wide = sqrt(wide * wide + pixel * pixel * 0.12);       // a spot narrower than an output pixel would flicker
    sum += c * exp(-0.5 * d * d / (wide * wide)) / (wide * 2.50662827);
  }
  return sum;
}

void main() {
  vec2 q = uv * 2.0 - 1.0; q *= 1.0 + view.w * vec2(0.6, 1.0) * q.yx * q.yx; vec2 at = q * 0.5 + 0.5;
  vec3 c = info.z < 0.0 ? beam(at, -1.0, info.y / view.y)
    : mix(beam(at, info.z, info.y / view.y), beam(at, 1.0 - info.z, info.y / view.y), 0.3);      // the eye still holds part of the field before
  // Stripes. What a stripe cannot show because a monitor's pixel has a limit goes to its neighbours, so the brightness stays right.
  float n = info.w, x = mod(floor(gl_FragCoord.x), max(n, 1.0));
  if (n > 1.5) {
    vec3 on, share = vec3(1.0 / 3.0);
    if (n < 2.5) { on = x < 0.5 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 1.0); share = vec3(0.5); }
    else { vec3 from = vec3(0.0, 1.0, 2.0) * n / 3.0; on = clamp(min(vec3(x + 1.0), from + n / 3.0) - max(vec3(x), from), 0.0, 1.0); }
    on = mix(share, on, 0.7);                // the beam also lights a little of the stripes beside its own
    c = min(c, vec3(1.0)); vec3 lit = min(c / share, vec3(1.0)); c = on * lit + (1.0 - on) * (c - share * lit) / (1.0 - share);
  }
  c = mix(c, textureLod(glow, at, 0.0).rgb, view.z);
  // The glass ends in round corners.
  vec2 size = vec2(4.0, 3.0), edge = abs(q) * size - size + 0.12; float out_ = length(max(edge, 0.0)) + min(max(edge.x, edge.y), 0.0) - 0.12, soft = 6.0 / view.y;
  c *= clamp(0.5 - out_ / soft, 0.0, 1.0);
  result = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}
