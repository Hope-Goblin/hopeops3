#version 450
// Shade where surfaces meet (renderer_ambient.cpp), before its first step: every
// other pixel of the scene's depth, in a picture of its own. The shade's taps
// go far apart, and out of the scene's own depth each was a wait for memory.
precision highp float;
layout(set = 0, binding = 0) uniform sampler2D depth;
layout(location = 0) out float half_;
void main() { half_ = texelFetch(depth, ivec2(gl_FragCoord.xy) * 2, 0).r; }
