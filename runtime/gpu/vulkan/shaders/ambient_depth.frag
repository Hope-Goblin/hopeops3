#version 450
// Shade where surfaces meet (renderer_ambient.cpp), before its first step: every
// other pixel of the scene's depth, in a picture of its own. The shade's taps
// go far apart, and out of the scene's own depth each was a wait for memory.
precision highp float;
layout(set = 0, binding = 0) uniform sampler2D depth;
// The depth's pixels to one of the scene's, more than one where the scene is
// drawn smaller than its surface (renderer_scene.cpp) and its depth stretched.
layout(push_constant) uniform Push { vec2 stretch; } push;
layout(location = 0) out float half_;
void main() { half_ = texelFetch(depth, ivec2((floor(gl_FragCoord.xy) * 2.0 + 0.5) * push.stretch), 0).r; }
