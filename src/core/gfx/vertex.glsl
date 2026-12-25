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
// Numbers the record of a quad with a world in u_objects, 0 for none.
layout(location = 4) in uint a_object;

uniform mat4 u_view;
uniform mat4 u_projection;
uniform vec4 u_output;
uniform int u_fog;
uniform vec2 u_fog_range;
// 0 maps positions with u_view and u_projection, 1 takes them as
// pre-transformed, and 2 projects them with u_view_projection as DXVK
// does, the viewport placing them.
uniform int u_transform;
uniform vec4 u_screen_map;
uniform mat4 u_view_projection;
uniform vec2 u_depth;
// Holds 5 texels per record, 204 records per row: world times view times
// projection, then the z column of world times view.
uniform highp sampler2D u_objects;

out vec4 v_color;
out vec2 v_uv;
flat out vec4 v_rect;
flat out vec4 v_factor;
out float v_fog;

// Returns p times m with each sum as DXVK's dp4 makes it: the first
// product unfused, then fused multiply-adds.
vec4 transform_dp4(vec4 p, mat4 m)
{
    vec4 result;
    for (int i = 0; i < 4; i++) {
#ifdef GL_ARB_gpu_shader5
        precise float sum = p.x * m[0][i];
        sum = fma(p.y, m[1][i], sum);
        sum = fma(p.z, m[2][i], sum);
        sum = fma(p.w, m[3][i], sum);
#else
        float sum = p.x * m[0][i] + p.y * m[1][i] + p.z * m[2][i]
            + p.w * m[3][i];
#endif
        result[i] = sum;
    }
    return result;
}

// Returns the dot product of p and column as transform_dp4 makes each sum.
float dp4(vec4 p, vec4 column)
{
#ifdef GL_ARB_gpu_shader5
    precise float sum = p.x * column.x;
    sum = fma(p.y, column.y, sum);
    sum = fma(p.z, column.z, sum);
    sum = fma(p.w, column.w, sum);
#else
    float sum = p.x * column.x + p.y * column.y + p.z * column.z
        + p.w * column.w;
#endif
    return sum;
}

// Returns the clip-space z for depth from 0 to 1 at w. DXVK keeps
// Direct3D's depth from 0 to 1; mapping it to OpenGL's -1 to 1 and back
// loses a bit, which flips ties of a 16-bit depth test between coplanar
// quads. With glClipControl's GL_ZERO_TO_ONE the depth passes unchanged.
float clip_depth(float depth, float w)
{
#ifdef DEPTH_ZERO_TO_ONE
    return depth;
#else
    return depth * 2.0 - w;
#endif
}

void main()
{
    vec4 view_position = u_view * vec4(a_position, 1.0);
    vec4 clip = u_projection * view_position;
    gl_Position = vec4(
        clip.xy * u_output.xy + clip.w * u_output.zw,
        clip_depth(clip.z, clip.w), clip.w);
    if (u_transform == 2) {
        // Projects and places for fog as DXVK does, through WorldViewProj
        // and WorldView.
        vec4 p = vec4(a_position, 1.0);
        vec4 projected;
        if (a_object != 0u) {
            // The quad's own WorldViewProj and fog column, as DXVK uses them.
            int x = int(a_object % 204u) * 5;
            int y = int(a_object / 204u);
            mat4 world_view_projection = mat4(
                texelFetch(u_objects, ivec2(x, y), 0),
                texelFetch(u_objects, ivec2(x + 1, y), 0),
                texelFetch(u_objects, ivec2(x + 2, y), 0),
                texelFetch(u_objects, ivec2(x + 3, y), 0));
            projected = transform_dp4(p, world_view_projection);
            view_position.z = dp4(p, texelFetch(u_objects, ivec2(x + 4, y), 0));
        } else {
            projected = transform_dp4(p, u_view_projection);
            view_position = transform_dp4(p, u_view);
        }
        // u_depth maps depth to the viewport's, from 0 to 1.
        float depth = projected.z * u_depth.x + projected.w * u_depth.y;
        gl_Position = vec4(
            projected.x, -projected.y, clip_depth(depth, projected.w),
            projected.w);
    }
    if (u_transform == 1) {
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
    // Direct3D's D3DTA_TFACTOR: each byte times the float nearest 1/255,
    // as DXVK unpacks it, not divided by 255.
    v_factor = floor(a_color * 255.0 + 0.5) * (1.0 / 255.0);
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
