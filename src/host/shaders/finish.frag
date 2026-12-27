#version 450
// The last step before the screen: sharpness, the light around bright things, and the light of an HDR screen.
// Sharpness follows AMD FidelityFX CAS (Copyright (c) 2019 Advanced Micro Devices, Inc., MIT licence, see THIRD_PARTY_NOTICES.md).
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 2, binding = 1) uniform sampler2D glow;
layout(set = 3, binding = 0) uniform Finish { vec4 info; };       // sharpness 0 to 1, bloom 0 to 1, HDR: value of white (0 for an ordinary screen) and how much brighter highlights may be
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;

ivec2 size, p;
vec3 at(int x, int y) { return textureLod(picture, (vec2(clamp(p + ivec2(x, y), ivec2(0), size - 1)) + 0.5) / vec2(size), 0.0).rgb; }

void main() {
  size = textureSize(picture, 0); p = ivec2(uv * vec2(size)); vec3 c = at(0, 0); vec4 around = info.y > 0.0 || info.z > 0.0 ? textureLod(glow, uv, 0.0) : vec4(0.0);
  if (info.x > 0.0) {
    vec3 up = at(0, -1), left = at(-1, 0), right = at(1, 0), down = at(0, 1), low = min(c, min(min(up, down), min(left, right))), high = max(c, max(max(up, down), max(left, right)));
    vec3 a = at(-1, -1), b = at(1, -1), d = at(-1, 1), e = at(1, 1); low += min(low, min(min(a, b), min(d, e))); high += max(high, max(max(a, b), max(d, e)));
    float room = clamp(min(low.g, 2.0 - high.g) / max(high.g, 1.0 / 1024.0), 0.0, 1.0), w = -sqrt(room) / mix(8.0, 5.0, info.x);     // less where little room is left, so edges get no rings
    c = clamp((c + (up + left + right + down) * w) / (1.0 + 4.0 * w), 0.0, 1.0);
  }
  if (info.y > 0.0) { vec3 light = around.rgb * info.y * 0.6; c = sqrt(1.0 - (1.0 - c * c) * (1.0 - clamp(light, 0.0, 1.0))); }
  if (info.z > 0.0) {
    // Only things brighter than what is around them shine. A white screen stays as bright as other white windows.
    float most = max(c.r, max(c.g, c.b)), shine = smoothstep(0.75, 1.0, most) * (1.0 - smoothstep(0.25, 0.7, around.a));
    c = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)) * info.z * (1.0 + (info.w - 1.0) * shine);
  }
  result = vec4(c, 1.0);
}
