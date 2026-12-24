#version 450

layout(location = 0) in vec2 frag_texcoord;
layout(location = 1) in vec4 frag_color;
layout(location = 2) in vec3 frag_specular;
layout(location = 3) in float frag_fog;
layout(location = 4) flat in vec4 frag_uv_rect;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D guest_texture;

// False for pipelines of draws without an alpha test (texture_params.w 0):
// the discard below is then compiled out, so tiled GPUs keep their early
// depth test and hidden surface removal for them.
layout(constant_id = 0) const bool kAlphaTest = true;

layout(push_constant) uniform Push {
    mat4 transform;
    vec4 viewport;
    vec4 texture_params; // x: texture enabled (+2 clamp u, +4 clamp v, +8 enlarge along edges), y: texture function, z: alpha ref, w: alpha func
    vec4 uv_transform;
    vec4 view_z;
} push;

// Only the fog colour is read here; the block is described in ge.vert.
layout(set = 1, binding = 0) uniform Environment {
    vec4 ambient;
    vec4 fog;
    vec4 fog_color;
} lighting;

// One texel of the artwork, kept inside the tile's own range of the atlas.
vec4 artwork_texel(vec2 at, vec2 size, int flags) {
    vec2 uv = clamp(at / size, frag_uv_rect.xy, frag_uv_rect.zw);
    vec2 half_texel = 0.5 / size;
    if ((flags & 2) != 0) uv.x = clamp(uv.x, half_texel.x, 1.0 - half_texel.x);
    if ((flags & 4) != 0) uv.y = clamp(uv.y, half_texel.y, 1.0 - half_texel.y);
    return textureLod(guest_texture, uv, 0.0);
}

// Enlarges artwork with less blur than bilinear filtering and no invented
// smoothness: a Catmull-Rom resample, which keeps the texture's own grain, held
// to the range of the four texels around the point so nothing rings. Only a
// strong, straight edge (an outline, lettering) is firmed up beyond that.
vec4 enlarge(vec2 uv, vec2 size, int flags, bool use_alpha) {
    vec2 point = uv * size - 0.5;
    vec2 base = floor(point);
    vec2 f = point - base;
    vec4 t[16];
    float luma[16];
    for (int i = 0; i < 16; ++i) {
        t[i] = artwork_texel(base + vec2(float(i & 3) - 0.5, float(i >> 2) - 0.5), size, flags);
        // What a transparent texel's colour is does not show.
        if (use_alpha) t[i].rgb *= t[i].a;
        luma[i] = dot(t[i].rgb, vec3(0.299, 0.587, 0.114)) + (use_alpha ? t[i].a : 0.0);
    }
    // The gradients' structure tensor over the patch, nearer ones counting more.
    float xx = 0.0, yy = 0.0, xy = 0.0;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            int i = y * 4 + x;
            float gx = 0.5 * (luma[i + 1] - luma[i] + luma[i + 5] - luma[i + 4]);
            float gy = 0.5 * (luma[i + 4] - luma[i] + luma[i + 5] - luma[i + 1]);
            vec2 d = vec2(float(x), float(y)) - 0.5 - f;
            float w = exp(-0.7 * dot(d, d));
            xx += w * gx * gx;
            yy += w * gy * gy;
            xy += w * gx * gy;
        }
    }
    float spread = sqrt((xx - yy) * (xx - yy) + 4.0 * xy * xy);
    float coherence = spread / (xx + yy + 1e-4);
    float angle = 0.5 * atan(2.0 * xy, xx - yy + 1e-7);
    vec2 across = vec2(cos(angle), sin(angle));
    vec2 along = vec2(-across.y, across.x);
    vec2 f2 = f * f, f3 = f2 * f;
    vec4 wx = vec4(-0.5 * f3.x + f2.x - 0.5 * f.x, 1.5 * f3.x - 2.5 * f2.x + 1.0,
                   -1.5 * f3.x + 2.0 * f2.x + 0.5 * f.x, 0.5 * f3.x - 0.5 * f2.x);
    vec4 wy = vec4(-0.5 * f3.y + f2.y - 0.5 * f.y, 1.5 * f3.y - 2.5 * f2.y + 1.0,
                   -1.5 * f3.y + 2.0 * f2.y + 0.5 * f.y, 0.5 * f3.y - 0.5 * f2.y);
    vec4 grain = vec4(0.0), line = vec4(0.0);
    float total = 0.0;
    for (int i = 0; i < 16; ++i) {
        grain += wx[i & 3] * wy[i >> 2] * t[i];
        vec2 d = vec2(float(i & 3) - 1.0, float(i >> 2) - 1.0) - f;
        float a = dot(d, across);
        float b = dot(d, along);
        float w = exp(-(2.1 * a * a + 0.9 * b * b));
        line += w * t[i];
        total += w;
    }
    line /= total;
    vec4 value = clamp(grain, min(min(t[5], t[6]), min(t[9], t[10])), max(max(t[5], t[6]), max(t[9], t[10])));
    // The two sides of the edge, a texel and a bit away on either side.
    vec4 low = line, high = line;
    for (int i = 0; i < 16; ++i) {
        vec2 d = vec2(float(i & 3) - 1.0, float(i >> 2) - 1.0) - f;
        vec4 near = mix(line, t[i], 1.0 - smoothstep(1.0, 3.2, dot(d, d)));
        low = min(low, near);
        high = max(high, near);
    }
    vec4 range = high - low;
    vec4 place = clamp((line - low) / max(range, vec4(1e-4)), 0.0, 1.0);
    vec4 firm = low + range * smoothstep(vec4(0.2), vec4(0.8), place);
    float contrast = max(max(range.r, range.g), max(range.b, use_alpha ? range.a : 0.0));
    value = mix(value, firm, smoothstep(0.35, 0.7, contrast) * smoothstep(0.55, 0.9, coherence) * 0.85);
    if (use_alpha) value.rgb = min(value.rgb / max(value.a, 1.0 / 512.0), vec3(1.0));
    return value;
}

void main() {
    vec4 color = frag_color;
    if (push.texture_params.x > 0.5) {
        vec2 uv = clamp(frag_texcoord, frag_uv_rect.xy, frag_uv_rect.zw);
        // The GE's clamp wrap mode, per axis (texture_params.x bits 1 and 2):
        // the sampler repeats, so the coordinate stays between the centres of
        // the edge texels, which is what clamping to the edge samples.
        int flags = int(push.texture_params.x + 0.5);
        if ((flags & 6) != 0) {
            vec2 half_texel = 0.5 / vec2(textureSize(guest_texture, 0));
            if ((flags & 2) != 0) uv.x = clamp(uv.x, half_texel.x, 1.0 - half_texel.x);
            if ((flags & 4) != 0) uv.y = clamp(uv.y, half_texel.y, 1.0 - half_texel.y);
        }
        vec4 texel = texture(guest_texture, uv);
        if ((flags & 8) != 0) {
            // Only a texture drawn clearly larger than its texels gains from
            // it, and it fades out before that; a picture the renderer drew
            // itself is already at the target's size.
            vec2 size = vec2(textureSize(guest_texture, 0));
            vec2 footprint = fwidth(frag_texcoord) * size;
            float enlarged = 1.0 - smoothstep(0.4, 0.75, max(footprint.x, footprint.y));
            if (enlarged > 0.0)
                texel = mix(texel, enlarge(uv, size, flags, (int(push.texture_params.y + 0.5) & 8) != 0), enlarged);
        }
        // texture_params.y: the GE's texture function (bits 0-2), whether
        // alpha comes from the texture (TCC, bit 3) and colour doubling (bit 4).
        int packed = int(push.texture_params.y + 0.5);
        int function = packed & 7;
        bool texture_alpha = (packed & 8) != 0;
        bool doubled = (packed & 16) != 0;
        float alpha = texture_alpha ? color.a * texel.a : color.a;
        if (function == 0) {          // modulate
            color = vec4(color.rgb * texel.rgb, alpha);
        } else if (function == 1) {   // decal
            color = vec4(mix(color.rgb, texel.rgb, texture_alpha ? texel.a : 1.0), color.a);
        } else if (function == 2) {   // blend
            color = vec4(mix(color.rgb, texel.rgb, texel.rgb), alpha);
        } else if (function == 4) {   // add
            color = vec4(color.rgb + texel.rgb, alpha);
        } else {                      // replace and the reserved functions
            color = vec4(texel.rgb, texture_alpha ? texel.a : color.a);
        }
        if (doubled) color.rgb *= 2.0;
        color.rgb = min(color.rgb, vec3(1.0));
    }

    // A separate specular term is added after texturing, then fog blends
    // towards its colour; neither touches alpha.
    color.rgb = min(color.rgb + frag_specular, vec3(1.0));
    if ((int(push.viewport.w + 0.5) & 1) != 0) color.rgb = mix(lighting.fog_color.rgb, color.rgb, clamp(frag_fog, 0.0, 1.0));

    // PSP alpha test, evaluated per fragment.
    if (!kAlphaTest) {
        out_color = color;
        return;
    }
    int alpha_function = int(push.texture_params.w + 0.5);
    float reference = push.texture_params.z / 255.0;
    float alpha = color.a;
    bool passed = true;
    // GE comparisons: 0 never, 1 always, then equal, not equal, less,
    // less or equal, greater, greater or equal.
    if (alpha_function == 0) passed = false;                     // never
    else if (alpha_function == 1) passed = true;                 // always
    else if (alpha_function == 2) passed = abs(alpha - reference) < 0.002;
    else if (alpha_function == 3) passed = abs(alpha - reference) >= 0.002;
    else if (alpha_function == 4) passed = alpha < reference;
    else if (alpha_function == 5) passed = alpha <= reference;
    else if (alpha_function == 6) passed = alpha > reference;
    else if (alpha_function == 7) passed = alpha >= reference;
    if (!passed) discard;

    out_color = color;
}
