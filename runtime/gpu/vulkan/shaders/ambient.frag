#version 450
// Shade where surfaces meet (renderer_ambient.cpp), first step: for each pixel
// of a picture half the scene's size, how much of the half sphere over the
// surface is closed off by what is near it, from the scene's depth alone. The
// estimator is the one of "Scalable Ambient Obscurance" (McGuire, Mara and
// Luebke, 2012), written anew for this depth and with eight taps.
//
// The title's depth is the nearest plane's distance over the pixel's own, one
// at that plane and nought at infinity, so a distance is one division away,
// and everything here is in units of the nearest plane.
precision highp float;
layout(set = 0, binding = 0) uniform sampler2D depth;   // every other pixel of the scene's (ambient_depth.frag)
layout(push_constant) uniform Push
{
    vec4 view;      // one over the scene's size; the tangents of half its angles
    vec4 shade;     // the radius; how dark; the distance the shade is gone at; depths over this are the hands'
} push;
layout(location = 0) out uint packed_;  // the light left and the depth, half precision each, for the second step

const int kTaps = 8;

vec3 PlaceOf(vec2 at, float d) { return vec3((at * 2.0 - 1.0) * push.view.zw, 1.0) / d; }

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float d = texelFetch(depth, pixel, 0).r;
    packed_ = packHalf2x16(vec2(1.0, d));
    if (d <= 1.0 / push.shade.z || d > push.shade.w) return;

    vec2 at = (vec2(pixel * 2) + 0.5) * push.view.xy;
    vec3 here = PlaceOf(at, d);
    // The surface's own direction: of the neighbours on either side, the one
    // nearer in depth, so an edge does not bend it.
    float l = texelFetch(depth, pixel - ivec2(1, 0), 0).r, r = texelFetch(depth, pixel + ivec2(1, 0), 0).r;
    float u = texelFetch(depth, pixel - ivec2(0, 1), 0).r, b = texelFetch(depth, pixel + ivec2(0, 1), 0).r;
    vec2 step = push.view.xy * 2.0;
    vec3 across = abs(l - d) < abs(r - d) ? here - PlaceOf(at - vec2(step.x, 0.0), max(l, 1e-6))
                                          : PlaceOf(at + vec2(step.x, 0.0), max(r, 1e-6)) - here;
    vec3 down = abs(u - d) < abs(b - d) ? here - PlaceOf(at - vec2(0.0, step.y), max(u, 1e-6))
                                        : PlaceOf(at + vec2(0.0, step.y), max(b, 1e-6)) - here;
    vec3 normal = normalize(cross(down, across));
    if (dot(normal, here) > 0.0) normal = -normal;

    // The taps lie on a spiral, turned by a pattern of four by four pixels,
    // which is what the second step averages over.
    ivec2 cell = ivec2(gl_FragCoord.xy) & 3;
    float turn = float(((cell.x ^ cell.y) << 2 | cell.x) & 15) * (6.2831853 / 16.0);
    float radius = push.shade.x, inside = radius * radius;
    vec2 reach = min(vec2(0.5 * radius * d) / push.view.zw, vec2(0.12, 0.2));
    float closed = 0.0;
    // The picture is as large as the whole scene's; what is drawn of it may be less.
    ivec2 size = min(textureSize(depth, 0), ivec2(ceil(0.5 / push.view.xy)));
    for (int i = 0; i < kTaps; i++)
    {
        float share = (float(i) + 0.5) / float(kTaps);
        float angle = turn + float(i) * 2.3999632;
        // At a pixel's middle, where its depth was taken: on a wall seen
        // along its length half a pixel's error would pass for a hollow.
        ivec2 texel = ivec2((at + vec2(cos(angle), sin(angle)) * reach * share) / (push.view.xy * 2.0));
        if (any(lessThan(texel, ivec2(0))) || any(greaterThanEqual(texel, size))) continue;
        vec2 tap = (vec2(texel * 2) + 0.5) * push.view.xy;
        float there = texelFetch(depth, texel, 0).r;
        if (there > push.shade.w || there <= 0.0) continue;
        vec3 way = PlaceOf(tap, there) - here;
        float far = dot(way, way), up = dot(way, normal);
        float fall = max(inside - far, 0.0) / inside;
        closed += fall * fall * max((up - 0.012 * here.z) / (sqrt(far) + 0.01), 0.0);
    }
    float light = max(0.0, 1.0 - closed * push.shade.y * (2.0 / float(kTaps)));
    // Gone by a distance, where the title's own fog takes over.
    packed_ = packHalf2x16(vec2(mix(light, 1.0, smoothstep(0.5, 1.0, here.z / push.shade.z)), d));
}
