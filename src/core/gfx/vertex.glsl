#ifdef GL_ES
precision highp float;
precision highp int;
#else
#extension GL_ARB_gpu_shader5 : enable
#endif

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec2 a_uv;
layout(location = 3) in vec4 a_rect;

uniform mat4 u_view;
uniform mat4 u_projection;
uniform vec4 u_output;
uniform int u_fog;
uniform vec2 u_fog_range;
uniform int u_pretransformed;
uniform vec4 u_screen_map;

out vec4 v_color;
out vec2 v_uv;
flat out vec4 v_rect;
out float v_fog;

void main()
{
    vec4 view_position = u_view * vec4(a_position, 1.0);
    vec4 clip = u_projection * view_position;
    gl_Position = vec4(
        clip.xy * u_output.xy + clip.w * u_output.zw,
        clip.z * 2.0 - clip.w, clip.w);
    if (u_pretransformed != 0) {
        // The map's y points up, as Direct3D's NDC; the target's points down.
#ifdef GL_ARB_gpu_shader5
        precise vec2 ndc = fma(a_position.xy, u_screen_map.xy, u_screen_map.zw);
#else
        vec2 ndc = a_position.xy * u_screen_map.xy + u_screen_map.zw;
#endif
        gl_Position.xy = vec2(ndc.x, -ndc.y);
    }
    v_color = a_color;
    v_uv = a_uv;
    v_rect = a_rect;
    // u_fog is 0 without fog, 1 per vertex and 2 per pixel. Per vertex
    // clamps the factor before it is interpolated; the fragment shader
    // clamps it in both.
    v_fog = u_fog != 0
        ? (u_fog_range.y - view_position.z) / (u_fog_range.y - u_fog_range.x)
        : 1.0;
    if (u_fog == 1) {
        v_fog = clamp(v_fog, 0.0, 1.0);
    }
}
