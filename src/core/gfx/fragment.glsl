#ifdef GL_ES
precision highp float;
precision highp int;
precision highp sampler2D;
#endif

in vec4 v_color;
in vec2 v_uv;
flat in vec4 v_rect;
flat in vec4 v_factor;
in float v_fog;

uniform sampler2D u_texture;
uniform sampler2D u_palette;
uniform int u_indexed;
uniform int u_textured;
// 1 filters the texture by alpha: each of the four nearest texels weighs
// its color by its alpha, as filtering premultiplied texels does.
uniform int u_premultiplied;
// 1 wraps the texture, as the repeating sampler does.
uniform int u_repeat;
uniform int u_color_add;
uniform int u_alpha_test;
uniform int u_factor_color;
uniform int u_fog;
uniform vec3 u_fog_color;

out vec4 out_color;

// Returns the texel at p, wrapped or clamped as the sampler would.
vec4 fetch(ivec2 p, ivec2 size)
{
    p = u_repeat != 0 ? (p % size + size) % size : clamp(p, ivec2(0), size - 1);
    return texelFetch(u_texture, p, 0);
}

// Returns the bilinear sample at uv of the texels' colors weighted by their
// alpha, divided by the filtered alpha again.
vec4 sample_premultiplied(vec2 uv)
{
    ivec2 size = textureSize(u_texture, 0);
    vec2 st = uv * vec2(size) - 0.5;
    vec2 base = floor(st);
    vec2 f = st - base;
    ivec2 p = ivec2(base);
    vec4 t00 = fetch(p, size);
    vec4 t10 = fetch(p + ivec2(1, 0), size);
    vec4 t01 = fetch(p + ivec2(0, 1), size);
    vec4 t11 = fetch(p + ivec2(1, 1), size);
    vec4 top = mix(
        vec4(t00.rgb * t00.a, t00.a), vec4(t10.rgb * t10.a, t10.a), f.x);
    vec4 bottom = mix(
        vec4(t01.rgb * t01.a, t01.a), vec4(t11.rgb * t11.a, t11.a), f.x);
    vec4 sum = mix(top, bottom, f.y);
    return sum.a > 0.0 ? vec4(sum.rgb / sum.a, sum.a) : vec4(0.0);
}

void main()
{
    vec4 base = u_factor_color != 0 ? v_factor : v_color;
    vec4 color = base;
    if (u_textured != 0) {
        vec2 uv = clamp(v_uv, v_rect.xy, v_rect.zw);
        vec4 texel = u_premultiplied != 0 && u_indexed == 0
            ? sample_premultiplied(uv)
            : texture(u_texture, uv);
        if (u_indexed != 0) {
            int index = int(floor(texel.r * 255.0 + 0.5));
            texel = texelFetch(u_palette, ivec2(index, 0), 0);
        }
        color.rgb = u_color_add != 0
            ? min(texel.rgb + base.rgb, vec3(1.0))
            : texel.rgb * base.rgb;
        color.a = texel.a * base.a;
    }
    // Compares alpha as a byte, rounded, as Direct3D does.
    if (u_alpha_test != 0 && floor(color.a * 255.0 + 0.5) < 4.0) {
        discard;
    }
    if (u_fog != 0) {
        color.rgb = mix(u_fog_color, color.rgb, clamp(v_fog, 0.0, 1.0));
    }
    out_color = color;
}
