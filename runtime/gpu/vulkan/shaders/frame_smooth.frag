#version 450
// The frame through the display's colour table and with its edges smoothed, at
// the window's size (display_table.cpp, Draw; MW2_FRAME_WINDOW): in one pass
// what took a copy of the frame at its own size, a compute pass over the copy
// (frame_table.frag has why) and the window's own drawing pass
// (sharpen.frag's Smoothed, whose filter this is). The edges are found in the
// frame as the title drew it, before the table, whose curve is close to a
// straight line; the table is read once, for what comes out.
layout(set = 0, binding = 0) uniform mediump sampler2D frame;
layout(set = 0, binding = 1) uniform mediump sampler2D table;
layout(push_constant) uniform Push
{
    vec2 perPixel;   // one over the image's size
    vec2 look;       // MW2_CLARITY, 0 to 1; the rest unused
} push;
layout(location = 0) out mediump vec4 colour;

const float kEdgeThreshold = 1.0 / 8.0;
const float kEdgeThresholdMin = 1.0 / 24.0;
const float kReduceMul = 1.0 / 8.0;
const float kReduceMin = 1.0 / 128.0;
const float kSpanMax = 8.0;

float Luma(vec3 rgb) { return dot(rgb, vec3(0.299, 0.587, 0.114)); }

// MW2_CLARITY: detail smaller than the taps' ring drawn out, which costs no
// tap more, then a little contrast and colour, and a pattern finer than a step
// of the screen's to break up the bands of a dark wall.
vec3 Cleared(vec3 c, float lumaM, float ring)
{
    float k = push.look.x;
    if (k <= 0.0) return c;
    c += k * 0.9 * clamp(lumaM - ring, -0.07, 0.07);
    c = clamp(c, 0.0, 1.0);
    c = mix(c, c * c * (3.0 - 2.0 * c), 0.16 * k);
    c = mix(vec3(Luma(c)), c, 1.0 + 0.10 * k);
    highp float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    return c + (noise - 0.5) / 255.0;
}

vec3 Smoothed(vec2 at)
{
    vec2 texel = 1.0 / vec2(textureSize(frame, 0));
    vec3 nw = textureLod(frame, at + vec2(-1.0, -1.0) * texel, 0.0).rgb;
    vec3 ne = textureLod(frame, at + vec2(1.0, -1.0) * texel, 0.0).rgb;
    vec3 sw = textureLod(frame, at + vec2(-1.0, 1.0) * texel, 0.0).rgb;
    vec3 se = textureLod(frame, at + vec2(1.0, 1.0) * texel, 0.0).rgb;
    vec3 m = textureLod(frame, at, 0.0).rgb;
    float lumaNw = Luma(nw), lumaNe = Luma(ne), lumaSw = Luma(sw), lumaSe = Luma(se), lumaM = Luma(m);
    float lumaMin = min(lumaM, min(min(lumaNw, lumaNe), min(lumaSw, lumaSe)));
    float lumaMax = max(lumaM, max(max(lumaNw, lumaNe), max(lumaSw, lumaSe)));
    float ring = 0.25 * (lumaNw + lumaNe + lumaSw + lumaSe);
    if (lumaMax - lumaMin < max(kEdgeThresholdMin, lumaMax * kEdgeThreshold)) return Cleared(m, lumaM, ring);

    vec2 direction = vec2(-((lumaNw + lumaNe) - (lumaSw + lumaSe)), (lumaNw + lumaSw) - (lumaNe + lumaSe));
    float reduce = max((lumaNw + lumaNe + lumaSw + lumaSe) * (0.25 * kReduceMul), kReduceMin);
    float scale = 1.0 / (min(abs(direction.x), abs(direction.y)) + reduce);
    direction = clamp(direction * scale, vec2(-kSpanMax), vec2(kSpanMax)) * texel;

    vec3 two = 0.5 * (textureLod(frame, at + direction * (1.0 / 3.0 - 0.5), 0.0).rgb +
                      textureLod(frame, at + direction * (2.0 / 3.0 - 0.5), 0.0).rgb);
    vec3 four = two * 0.5 + 0.25 * (textureLod(frame, at + direction * -0.5, 0.0).rgb +
                                    textureLod(frame, at + direction * 0.5, 0.0).rgb);
    float lumaFour = Luma(four);
    vec3 along = (lumaFour < lumaMin || lumaFour > lumaMax) ? two : four;
    return Cleared(along, Luma(along), ring);
}

void main()
{
    // Between the table's entries, not at the nearest: what the filter above
    // makes is not one of the frame's own 256 values.
    vec3 at = Smoothed(gl_FragCoord.xy * push.perPixel) * (255.0 / 256.0) + 0.5 / 256.0;
    colour = vec4(textureLod(table, vec2(at.r, 0.5), 0.0).r, textureLod(table, vec2(at.g, 0.5), 0.0).g,
                  textureLod(table, vec2(at.b, 0.5), 0.0).b, 1.0);
}
