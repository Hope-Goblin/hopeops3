#version 450
// A depth surface, or a part of it, into another: the texel this pixel's own
// falls on, `from` it and `step` apart, is written as this pixel's depth
// (runtime/gpu/vulkan/renderer_depth_copy.cpp). Out of a multisampled
// surface, its first sample.
layout(set = 0, binding = 0) uniform sampler2DMS depth;
layout(push_constant) uniform Push { vec2 from, step; };
void main()
{
    gl_FragDepth = texelFetch(depth, ivec2(floor(gl_FragCoord.xy * step + from)), 0).r;
}
