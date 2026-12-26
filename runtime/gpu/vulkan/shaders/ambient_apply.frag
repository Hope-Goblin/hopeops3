#version 450
// Shade where surfaces meet (renderer_ambient.cpp), second step: the four by
// four pixels round each of the scene's, of those on the same surface, laid
// over the scene by multiplication.
precision highp float;
layout(set = 0, binding = 0) uniform usampler2D shade;
layout(set = 0, binding = 1) uniform sampler2D depth;
layout(push_constant) uniform Push
{
    vec4 size;      // one over the shade's size; depths over z are the hands'; w: show the shade alone
    vec2 stretch;   // the depth's pixels to one of the scene's (ambient_depth.frag)
} push;
layout(location = 0) out vec4 colour;

void main()
{
    float d = texelFetch(depth, ivec2(gl_FragCoord.xy * push.stretch), 0).r;
    if (d <= 0.0 || d > push.size.z) { if (push.size.w > 0.5) { colour = vec4(vec3(0.06), 1.0); return; } discard; }
    // Four gathers cover the four by four.
    vec2 at = gl_FragCoord.xy * 0.5 * push.size.xy;
    float sum = 0.0, weights = 1e-4;
    for (int y = -1; y <= 1; y += 2)
        for (int x = -1; x <= 1; x += 2)
        {
            vec2 tap = at + vec2(x, y) * push.size.xy;
            uvec4 both = textureGather(shade, tap, 0);
            vec2 p = unpackHalf2x16(both.x), q = unpackHalf2x16(both.y), r = unpackHalf2x16(both.z), s = unpackHalf2x16(both.w);
            vec4 light = vec4(p.x, q.x, r.x, s.x), there = vec4(p.y, q.y, r.y, s.y);
            vec4 same = max(vec4(0.0), 1.0 - abs(there / d - 1.0) * 24.0);
            sum += dot(light, same);
            weights += dot(same, vec4(1.0));
        }
    float light = weights > 0.01 ? sum / weights : 1.0;
    colour = vec4(vec3(push.size.w > 0.5 ? pow(light, 6.0) * 0.04 : light), 1.0);
}
