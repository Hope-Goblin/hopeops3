#version 450
// A depth surface, or a part of it, into another: the texel `from` this pixel's
// own is written as this pixel's depth (runtime/gpu/vulkan/renderer_depth_copy.cpp).
layout(set = 0, binding = 0) uniform sampler2D depth;
layout(push_constant) uniform Push { ivec2 from; };
void main()
{
    gl_FragDepth = texelFetch(depth, ivec2(gl_FragCoord.xy) + from, 0).r;
}
