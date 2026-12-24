#version 450

// Enhanced lighting (video.lighting): applied to the game's 3D scene once a
// frame, before the game draws its interface over it, so the HUD keeps the
// original look.
//
// - Ambient occlusion from the depth buffer alone: a pixel with nearer
//   surfaces around it (a crease, the foot of a wall, under a tree) is
//   darkened, as the depth buffer's unsharp mask does (Luft et al. 2006).
//   It needs no projection, which the pass does not know.
// - Aerial haze: distant ground, trees and buildings fade a little towards
//   the sky's colour, which gives an open course its depth.
// - Sharpening: a gentle unsharp mask that firms up the game's small
//   textures drawn at high resolution.
// - Bloom: bright areas glow, from the frame's blurred mip levels.
// - A light grade: a little more contrast and colour.
//
// The frame's alpha is the guest's and is kept as it was.

layout(set = 0, binding = 0) uniform sampler2D frame;  // mip-mapped copy of the scene
layout(set = 0, binding = 1) uniform sampler2D depth;  // the target's depth, nearest

layout(push_constant) uniform Fx {
    // xy: one texel; z: occlusion strength; w: bloom strength.
    vec4 a;
    // x: grade strength; y: +1 when a larger depth is nearer, -1 otherwise;
    // z: the copy's last mip level; w: debug view (0 off, 1 depth, 2 occlusion).
    vec4 b;
    // x: haze strength; y: sharpening strength.
    vec4 c;
} fx;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;

// Nearer is larger, whatever way the game set its depth up.
float nearness(vec2 at) { return texture(depth, at).r * fx.b.y; }

float occlusion(float centre) {
    const int kPairs = 8;
    // About 1.5% of the picture's height: wide enough to read as shade, small
    // enough not to outline whole objects. x is scaled so the disc is round.
    const vec2 radius = vec2(0.02 * fx.a.x / fx.a.y, 0.02);
    float shade = 0.0;
    for (int i = 0; i < kPairs; ++i) {
        // A spiral at the golden angle covers the disc evenly; each point is
        // paired with its opposite.
        const float t = (float(i) + 0.5) / float(kPairs);
        const float angle = float(i) * 2.39996323;
        const vec2 offset = vec2(cos(angle), sin(angle)) * sqrt(t) * radius;
        const float a = nearness(uv + offset) - centre;
        const float b = nearness(uv - offset) - centre;
        // A depth buffer's values change linearly across a flat surface on
        // screen, so the pair's mean is the centre's own on any plane, however
        // it slopes: only a crease or a contact (the pair nearer than the
        // centre) shades. A pair far nearer is an object in front, whose
        // outline should not darken what lies behind it.
        // The depth buffer holds about 1/distance, so a difference over the
        // centre's own value is how much nearer, as a share of its distance:
        // the same measure for the golfer at the tee and a tree far away.
        const float scale = 1.0 / max(abs(centre), 1e-4);
        const float crease = 0.5 * (a + b) * scale;
        const float front = max(a, b) * scale;
        shade += clamp(crease * 40.0, 0.0, 1.0) * (1.0 - smoothstep(0.04, 0.12, front));
    }
    return shade / float(kPairs);
}

void main() {
    const vec4 source = textureLod(frame, uv, 0.0);
    vec3 rgb = source.rgb;
    const float centre = nearness(uv);

    if (fx.b.w > 0.5) {
        if (fx.b.w < 1.5) {
            // The depth to 24 bits across the channels, to read off a capture.
            const float d = clamp(texture(depth, uv).r, 0.0, 1.0);
            color = vec4(floor(d * 255.0) / 255.0, fract(d * 255.0), fract(d * 65025.0), source.a);
        } else {
            color = vec4(vec3(1.0 - occlusion(centre)), source.a);
        }
        return;
    }

    if (fx.c.y > 0.0) {
        // Unsharp mask against the four neighbours, held back on strong edges
        // so outlines do not ring.
        const vec2 t = fx.a.xy;
        const vec3 around = (textureLod(frame, uv + vec2(t.x, 0.0), 0.0).rgb + textureLod(frame, uv - vec2(t.x, 0.0), 0.0).rgb +
                             textureLod(frame, uv + vec2(0.0, t.y), 0.0).rgb + textureLod(frame, uv - vec2(0.0, t.y), 0.0).rgb) *
                            0.25;
        const vec3 detail = rgb - around;
        const float edge = dot(abs(detail), vec3(0.333));
        rgb = clamp(rgb + detail * fx.c.y * 2.0 * (1.0 - smoothstep(0.04, 0.15, edge)), 0.0, 1.0);
    }

    if (fx.a.z > 0.0) rgb *= 1.0 - fx.a.z * occlusion(centre);

    // Only where something was drawn (the cleared sky has no depth), and only
    // with a larger depth nearer, which the distance below assumes.
    if (fx.c.x > 0.0 && fx.b.y > 0.0 && centre > 0.0) {
        // Distance, in units where the ground at the camera's feet is about 2
        // and the horizon about 40, from the depth's 1/distance.
        const float distance = 1.0 / max(abs(centre), 1e-3);
        const float amount = (1.0 - exp(-distance * 0.012)) * fx.c.x;
        // The sky's colour: the whole frame's average, lifted towards a pale
        // blue, so a sunset course hazes warm and a clear one cool.
        const vec3 average = textureLod(frame, vec2(0.5), fx.b.z).rgb;
        const vec3 sky = mix(vec3(0.78, 0.86, 0.95), average, 0.35);
        rgb = mix(rgb, sky, amount);
    }

    if (fx.a.w > 0.0) {
        // Wide, soft blur from a few small mip levels; only what is bright
        // in it glows.
        const float top = fx.b.z;
        vec3 blur = textureLod(frame, uv, min(3.0, top)).rgb * 0.15 + textureLod(frame, uv, min(4.0, top)).rgb * 0.25 +
                    textureLod(frame, uv, min(5.0, top)).rgb * 0.3 + textureLod(frame, uv, min(6.0, top)).rgb * 0.3;
        const vec3 glow = max(blur - vec3(0.62), vec3(0.0)) / 0.38;
        // Screen blend: brightens without clipping to white.
        rgb = 1.0 - (1.0 - rgb) * (1.0 - glow * fx.a.w);
    }

    if (fx.b.x > 0.0) {
        const float luma = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
        vec3 graded = mix(vec3(luma), rgb, 1.12);                // a little more colour
        graded = mix(graded, graded * graded * (3.0 - 2.0 * graded), 0.25);  // gentle S-curve
        rgb = mix(rgb, clamp(graded, 0.0, 1.0), fx.b.x);
    }

    color = vec4(rgb, source.a);
}
