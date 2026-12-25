#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/gfx/backend.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define M_LOG_SIZE 2048

#ifndef GL_LOWER_LEFT
    #define GL_LOWER_LEFT 0x8CA1
#endif
#ifndef GL_ZERO_TO_ONE
    #define GL_ZERO_TO_ONE 0x935F
#endif
// Indexes the samplers: bit 0 sets repeat, bit 1 the linear filter for
// textures drawn smaller than their size and bit 2 for larger.
#define M_SAMPLER_REPEAT 1
#define M_SAMPLER_LINEAR_MIN 2
#define M_SAMPLER_LINEAR_MAG 4
#define M_SAMPLER_COUNT 8
// Lays out the object table: 5 RGBA32F texels per record, 204 records and
// 4 texels of padding per row, as vertex.glsl reads it.
#define M_TABLE_WIDTH 1024
#define M_RECORD_TEXELS 5
#define M_RECORDS_PER_ROW 204
#define M_TABLE_UNIT 2

static_assert(sizeof(GFX_PASS_OBJECT) == M_RECORD_TEXELS * 4 * sizeof(float));
static_assert(GFX_PASS_OBJECT_LIMIT % M_RECORDS_PER_ROW == 0);

// Lists the OpenGL functions the backend loads, by their name after "gl",
// the field that holds them, their return type, then their parameters.
#define M_GL_FUNCTIONS(FUNCTION)                                               \
    FUNCTION(GetString, get_string, const GLubyte *, GLenum name)              \
    FUNCTION(GetError, get_error, GLenum, void)                                \
    FUNCTION(Viewport, viewport, void, GLint x, GLint y, GLsizei w, GLsizei h) \
    FUNCTION(Scissor, scissor, void, GLint x, GLint y, GLsizei w, GLsizei h)   \
    FUNCTION(Enable, enable, void, GLenum cap)                                 \
    FUNCTION(Disable, disable, void, GLenum cap)                               \
    FUNCTION(                                                                  \
        ClearColor, clear_color, void, GLfloat r, GLfloat g, GLfloat b,        \
        GLfloat a)                                                             \
    FUNCTION(Clear, clear, void, GLbitfield mask)                              \
    FUNCTION(DepthFunc, depth_func, void, GLenum func)                         \
    FUNCTION(DepthMask, depth_mask, void, GLboolean flag)                      \
    FUNCTION(                                                                  \
        ColorMask, color_mask, void, GLboolean r, GLboolean g, GLboolean b,    \
        GLboolean a)                                                           \
    FUNCTION(BlendFunc, blend_func, void, GLenum source, GLenum destination)   \
    FUNCTION(PixelStorei, pixel_storei, void, GLenum name, GLint value)        \
    FUNCTION(GenTextures, gen_textures, void, GLsizei n, GLuint *textures)     \
    FUNCTION(                                                                  \
        DeleteTextures, delete_textures, void, GLsizei n,                      \
        const GLuint *textures)                                                \
    FUNCTION(BindTexture, bind_texture, void, GLenum target, GLuint texture)   \
    FUNCTION(ActiveTexture, active_texture, void, GLenum unit)                 \
    FUNCTION(                                                                  \
        TexImage2D, tex_image_2d, void, GLenum target, GLint level,            \
        GLint format, GLsizei w, GLsizei h, GLint border,                      \
        GLenum source_format, GLenum type, const void *pixels)                 \
    FUNCTION(                                                                  \
        TexSubImage2D, tex_sub_image_2d, void, GLenum target, GLint level,     \
        GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type,    \
        const void *pixels)                                                    \
    FUNCTION(                                                                  \
        TexParameteri, tex_parameteri, void, GLenum target, GLenum name,       \
        GLint value)                                                           \
    FUNCTION(                                                                  \
        CopyTexSubImage2D, copy_tex_sub_image_2d, void, GLenum target,         \
        GLint level, GLint x, GLint y, GLint source_x, GLint source_y,         \
        GLsizei w, GLsizei h)                                                  \
    FUNCTION(GenSamplers, gen_samplers, void, GLsizei n, GLuint *samplers)     \
    FUNCTION(                                                                  \
        DeleteSamplers, delete_samplers, void, GLsizei n,                      \
        const GLuint *samplers)                                                \
    FUNCTION(                                                                  \
        SamplerParameteri, sampler_parameteri, void, GLuint sampler,           \
        GLenum name, GLint value)                                              \
    FUNCTION(BindSampler, bind_sampler, void, GLuint unit, GLuint sampler)     \
    FUNCTION(GenFramebuffers, gen_framebuffers, void, GLsizei n, GLuint *ids)  \
    FUNCTION(                                                                  \
        DeleteFramebuffers, delete_framebuffers, void, GLsizei n,              \
        const GLuint *ids)                                                     \
    FUNCTION(                                                                  \
        BindFramebuffer, bind_framebuffer, void, GLenum target, GLuint id)     \
    FUNCTION(                                                                  \
        FramebufferTexture2D, framebuffer_texture_2d, void, GLenum target,     \
        GLenum attachment, GLenum texture_target, GLuint texture, GLint level) \
    FUNCTION(                                                                  \
        FramebufferRenderbuffer, framebuffer_renderbuffer, void,               \
        GLenum target, GLenum attachment, GLenum renderbuffer_target,          \
        GLuint renderbuffer)                                                   \
    FUNCTION(                                                                  \
        CheckFramebufferStatus, check_framebuffer_status, GLenum,              \
        GLenum target)                                                         \
    FUNCTION(                                                                  \
        GetFramebufferAttachmentParameteriv,                                   \
        get_framebuffer_attachment_parameteriv, void, GLenum target,           \
        GLenum attachment, GLenum name, GLint *value)                          \
    FUNCTION(                                                                  \
        BlitFramebuffer, blit_framebuffer, void, GLint sx0, GLint sy0,         \
        GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1,      \
        GLbitfield mask, GLenum filter)                                        \
    FUNCTION(                                                                  \
        GenRenderbuffers, gen_renderbuffers, void, GLsizei n, GLuint *ids)     \
    FUNCTION(                                                                  \
        DeleteRenderbuffers, delete_renderbuffers, void, GLsizei n,            \
        const GLuint *ids)                                                     \
    FUNCTION(                                                                  \
        BindRenderbuffer, bind_renderbuffer, void, GLenum target, GLuint id)   \
    FUNCTION(                                                                  \
        RenderbufferStorage, renderbuffer_storage, void, GLenum target,        \
        GLenum format, GLsizei w, GLsizei h)                                   \
    FUNCTION(CreateShader, create_shader, GLuint, GLenum type)                 \
    FUNCTION(                                                                  \
        ShaderSource, shader_source, void, GLuint shader, GLsizei count,       \
        const GLchar *const *strings, const GLint *lengths)                    \
    FUNCTION(CompileShader, compile_shader, void, GLuint shader)               \
    FUNCTION(                                                                  \
        GetShaderiv, get_shaderiv, void, GLuint shader, GLenum name,           \
        GLint *value)                                                          \
    FUNCTION(                                                                  \
        GetShaderInfoLog, get_shader_info_log, void, GLuint shader,            \
        GLsizei size, GLsizei *length, GLchar *log)                            \
    FUNCTION(DeleteShader, delete_shader, void, GLuint shader)                 \
    FUNCTION(CreateProgram, create_program, GLuint, void)                      \
    FUNCTION(AttachShader, attach_shader, void, GLuint program, GLuint shader) \
    FUNCTION(LinkProgram, link_program, void, GLuint program)                  \
    FUNCTION(                                                                  \
        GetProgramiv, get_programiv, void, GLuint program, GLenum name,        \
        GLint *value)                                                          \
    FUNCTION(                                                                  \
        GetProgramInfoLog, get_program_info_log, void, GLuint program,         \
        GLsizei size, GLsizei *length, GLchar *log)                            \
    FUNCTION(DeleteProgram, delete_program, void, GLuint program)              \
    FUNCTION(UseProgram, use_program, void, GLuint program)                    \
    FUNCTION(                                                                  \
        GetUniformLocation, get_uniform_location, GLint, GLuint program,       \
        const GLchar *name)                                                    \
    FUNCTION(Uniform1i, uniform_1i, void, GLint location, GLint value)         \
    FUNCTION(                                                                  \
        Uniform2f, uniform_2f, void, GLint location, GLfloat x, GLfloat y)     \
    FUNCTION(                                                                  \
        Uniform3f, uniform_3f, void, GLint location, GLfloat x, GLfloat y,     \
        GLfloat z)                                                             \
    FUNCTION(                                                                  \
        Uniform4f, uniform_4f, void, GLint location, GLfloat x, GLfloat y,     \
        GLfloat z, GLfloat w)                                                  \
    FUNCTION(                                                                  \
        UniformMatrix4fv, uniform_matrix_4fv, void, GLint location,            \
        GLsizei count, GLboolean transpose, const GLfloat *values)             \
    FUNCTION(GenVertexArrays, gen_vertex_arrays, void, GLsizei n, GLuint *ids) \
    FUNCTION(                                                                  \
        DeleteVertexArrays, delete_vertex_arrays, void, GLsizei n,             \
        const GLuint *ids)                                                     \
    FUNCTION(BindVertexArray, bind_vertex_array, void, GLuint id)              \
    FUNCTION(GenBuffers, gen_buffers, void, GLsizei n, GLuint *ids)            \
    FUNCTION(                                                                  \
        DeleteBuffers, delete_buffers, void, GLsizei n, const GLuint *ids)     \
    FUNCTION(BindBuffer, bind_buffer, void, GLenum target, GLuint id)          \
    FUNCTION(                                                                  \
        BufferData, buffer_data, void, GLenum target, GLsizeiptr size,         \
        const void *data, GLenum usage)                                        \
    FUNCTION(                                                                  \
        EnableVertexAttribArray, enable_vertex_attrib_array, void,             \
        GLuint index)                                                          \
    FUNCTION(                                                                  \
        VertexAttribPointer, vertex_attrib_pointer, void, GLuint index,        \
        GLint size, GLenum type, GLboolean normalized, GLsizei stride,         \
        const void *offset)                                                    \
    FUNCTION(                                                                  \
        VertexAttribIPointer, vertex_attrib_ipointer, void, GLuint index,      \
        GLint size, GLenum type, GLsizei stride, const void *offset)           \
    FUNCTION(                                                                  \
        VertexAttribI4ui, vertex_attrib_i4ui, void, GLuint index, GLuint x,    \
        GLuint y, GLuint z, GLuint w)                                          \
    FUNCTION(                                                                  \
        DisableVertexAttribArray, disable_vertex_attrib_array, void,           \
        GLuint index)                                                          \
    FUNCTION(                                                                  \
        DrawElements, draw_elements, void, GLenum mode, GLsizei count,         \
        GLenum type, const void *offset)                                       \
    FUNCTION(                                                                  \
        ReadPixels, read_pixels, void, GLint x, GLint y, GLsizei w, GLsizei h, \
        GLenum format, GLenum type, void *pixels)

typedef struct {
#define M_GL_FIELD(name_, field_, result_, ...)                                \
    result_(APIENTRY *field_)(__VA_ARGS__);
    M_GL_FUNCTIONS(M_GL_FIELD)
#undef M_GL_FIELD
    void(APIENTRY *clear_depth)(GLdouble depth);
    void(APIENTRY *clear_depthf)(GLfloat depth);
    // Only with ARB_viewport_array.
    void(APIENTRY *viewport_indexedf)(
        GLuint index, GLfloat x, GLfloat y, GLfloat w, GLfloat h);
    // Only with OpenGL 4.5 or ARB_clip_control, never on OpenGL ES.
    void(APIENTRY *clip_control)(GLenum origin, GLenum depth);
} M_GL;

typedef struct {
    GLuint framebuffer;
    GLuint color;
    GLuint depth;
    int32_t width;
    int32_t height;
    bool drawn;
} M_TARGET;

typedef struct {
    GLint view;
    GLint projection;
    GLint output;
    GLint texture;
    GLint palette;
    GLint indexed;
    GLint textured;
    GLint premultiplied;
    GLint repeat;
    GLint color_add;
    GLint alpha_ref;
    GLint factor_color;
    GLint fog;
    GLint fog_range;
    GLint fog_color;
    GLint transform;
    GLint screen_map;
    GLint view_projection;
    GLint depth;
    GLint objects;
} M_LOCATIONS;

typedef struct {
    M_GL gl;
    bool es;
    bool depth_zero_to_one; // clip-space depth runs from 0 to 1
    GLuint program;
    GLuint vertex_array;
    GLuint vertex_buffer;
    GLuint index_buffer;
    GLuint rect_buffer;
    GLuint number_buffer;
    // Holds the records of the screen pass's quads with a world, rows rows
    // high, of which the first uploaded records are current.
    GLuint table;
    int32_t table_rows;
    int32_t uploaded;
    int32_t index_quads;
    int32_t rect_quads;
    GLuint samplers[M_SAMPLER_COUNT];
    M_LOCATIONS locations;
    M_TARGET screen;
    M_TARGET output;
    M_TARGET history;
    M_TARGET *target;
    bool screen_16bit; // the screen and output targets are RGB565
    GFX_PASS pass;
    GFX_PASS_OUTPUT pass_output;
    uint32_t *indices;
    // Holds each vertex's texel rect: min u, min v, max u, max v.
    float (*rects)[4];
} M_BACKEND;

typedef struct {
    GLuint pixels;
    GLuint palette;
} M_TEXTURE;

static M_BACKEND m_Backend;

#include "core/gfx_shaders.h"

static RESULT M_LoadFunctions(void)
{
#define M_GL_LOAD(name_, field_, result_, ...)                                 \
    m_Backend.gl.field_ =                                                      \
        (typeof(m_Backend.gl.field_))SDL_GL_GetProcAddress("gl" #name_);       \
    FAIL_IF(                                                                   \
        m_Backend.gl.field_ == nullptr, "Cannot load gl" #name_ ": %s",        \
        SDL_GetError());
    M_GL_FUNCTIONS(M_GL_LOAD)
#undef M_GL_LOAD
    m_Backend.gl.clear_depth =
        (typeof(m_Backend.gl.clear_depth))SDL_GL_GetProcAddress("glClearDepth");
    m_Backend.gl.clear_depthf =
        (typeof(m_Backend.gl.clear_depthf))SDL_GL_GetProcAddress(
            "glClearDepthf");
    if (SDL_GL_ExtensionSupported("GL_ARB_viewport_array")) {
        m_Backend.gl.viewport_indexedf =
            (typeof(m_Backend.gl.viewport_indexedf))SDL_GL_GetProcAddress(
                "glViewportIndexedf");
    }
    return OK;
}

// Loads glClipControl where the context has it: OpenGL 4.5 or
// ARB_clip_control, never OpenGL ES. Needs the version, so it runs after
// M_LoadFunctions.
static void M_LoadClipControl(const char *const version)
{
    if (m_Backend.es) {
        return;
    }
    int major = 0;
    int minor = 0;
    const bool parsed = sscanf(version, "%d.%d", &major, &minor) == 2;
    const bool core_45 = parsed && (major > 4 || (major == 4 && minor >= 5));
    if (core_45 || SDL_GL_ExtensionSupported("GL_ARB_clip_control")) {
        m_Backend.gl.clip_control =
            (typeof(m_Backend.gl.clip_control))SDL_GL_GetProcAddress(
                "glClipControl");
    }
}

static RESULT M_CompileShader(
    const GLenum type, const char *const body, GLuint *const out)
{
    const M_GL *const gl = &m_Backend.gl;
    const char *const sources[] = {
        m_Backend.es ? "#version 300 es\n" : "#version 330 core\n",
        m_Backend.depth_zero_to_one ? "#define DEPTH_ZERO_TO_ONE\n" : "",
        body,
    };
    const GLuint shader = gl->create_shader(type);
    gl->shader_source(shader, 3, sources, nullptr);
    gl->compile_shader(shader);
    GLint compiled = GL_FALSE;
    gl->get_shaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        char log[M_LOG_SIZE] = {};
        gl->get_shader_info_log(shader, sizeof(log), nullptr, log);
        gl->delete_shader(shader);
        return FAIL("Cannot compile a shader: %s", log);
    }
    *out = shader;
    return OK;
}

static RESULT M_CreateProgram(void)
{
    const M_GL *const gl = &m_Backend.gl;
    GLuint vertex;
    GLuint fragment;
    MUST(M_CompileShader(GL_VERTEX_SHADER, m_VertexShader, &vertex));
    const RESULT result =
        M_CompileShader(GL_FRAGMENT_SHADER, m_FragmentShader, &fragment);
    if (!IS_OK(result)) {
        gl->delete_shader(vertex);
        return result;
    }
    const GLuint program = gl->create_program();
    gl->attach_shader(program, vertex);
    gl->attach_shader(program, fragment);
    gl->link_program(program);
    gl->delete_shader(vertex);
    gl->delete_shader(fragment);
    GLint linked = GL_FALSE;
    gl->get_programiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        char log[M_LOG_SIZE] = {};
        gl->get_program_info_log(program, sizeof(log), nullptr, log);
        gl->delete_program(program);
        return FAIL("Cannot link the shaders: %s", log);
    }
    m_Backend.program = program;
    M_LOCATIONS *const at = &m_Backend.locations;
    at->view = gl->get_uniform_location(program, "u_view");
    at->projection = gl->get_uniform_location(program, "u_projection");
    at->output = gl->get_uniform_location(program, "u_output");
    at->texture = gl->get_uniform_location(program, "u_texture");
    at->palette = gl->get_uniform_location(program, "u_palette");
    at->indexed = gl->get_uniform_location(program, "u_indexed");
    at->textured = gl->get_uniform_location(program, "u_textured");
    at->premultiplied = gl->get_uniform_location(program, "u_premultiplied");
    at->repeat = gl->get_uniform_location(program, "u_repeat");
    at->color_add = gl->get_uniform_location(program, "u_color_add");
    at->alpha_ref = gl->get_uniform_location(program, "u_alpha_ref");
    at->factor_color = gl->get_uniform_location(program, "u_factor_color");
    at->fog = gl->get_uniform_location(program, "u_fog");
    at->fog_range = gl->get_uniform_location(program, "u_fog_range");
    at->fog_color = gl->get_uniform_location(program, "u_fog_color");
    at->transform = gl->get_uniform_location(program, "u_transform");
    at->screen_map = gl->get_uniform_location(program, "u_screen_map");
    at->view_projection =
        gl->get_uniform_location(program, "u_view_projection");
    at->depth = gl->get_uniform_location(program, "u_depth");
    at->objects = gl->get_uniform_location(program, "u_objects");
    gl->use_program(program);
    gl->uniform_1i(at->texture, 0);
    gl->uniform_1i(at->palette, 1);
    gl->uniform_1i(at->objects, M_TABLE_UNIT);
    return OK;
}

static void M_FreeTarget(M_TARGET *const target)
{
    const M_GL *const gl = &m_Backend.gl;
    if (target->framebuffer != 0) {
        gl->delete_framebuffers(1, &target->framebuffer);
        gl->delete_textures(1, &target->color);
        gl->delete_renderbuffers(1, &target->depth);
    }
    *target = (M_TARGET) {};
}

static RESULT M_CreateTarget(
    M_TARGET *const target, const int32_t width, const int32_t height,
    const bool rgb565)
{
    const M_GL *const gl = &m_Backend.gl;
    M_FreeTarget(target);
    gl->gen_textures(1, &target->color);
    gl->bind_texture(GL_TEXTURE_2D, target->color);
    if (rgb565) {
        gl->tex_image_2d(
            GL_TEXTURE_2D, 0, GL_RGB565, width, height, 0, GL_RGB,
            GL_UNSIGNED_SHORT_5_6_5, nullptr);
    } else {
        gl->tex_image_2d(
            GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA,
            GL_UNSIGNED_BYTE, nullptr);
    }
    gl->tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl->tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl->gen_renderbuffers(1, &target->depth);
    gl->bind_renderbuffer(GL_RENDERBUFFER, target->depth);
    gl->renderbuffer_storage(
        GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, width, height);
    gl->gen_framebuffers(1, &target->framebuffer);
    gl->bind_framebuffer(GL_FRAMEBUFFER, target->framebuffer);
    gl->framebuffer_texture_2d(
        GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target->color, 0);
    gl->framebuffer_renderbuffer(
        GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, target->depth);
    const GLenum status = gl->check_framebuffer_status(GL_FRAMEBUFFER);
    GLint red_bits = 0;
    if (status == GL_FRAMEBUFFER_COMPLETE) {
        gl->get_framebuffer_attachment_parameteriv(
            GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
            GL_FRAMEBUFFER_ATTACHMENT_RED_SIZE, &red_bits);
    }
    gl->bind_framebuffer(GL_FRAMEBUFFER, 0);
    target->width = width;
    target->height = height;
    if (status != GL_FRAMEBUFFER_COMPLETE || (rgb565 && red_bits != 5)) {
        M_FreeTarget(target);
        return FAIL(
            "Cannot create a %dx%d %s render target", width, height,
            rgb565 ? "16-bit" : "32-bit");
    }
    return OK;
}

// Creates the screen or output target at the screen depth. Without 16-bit
// support, warns once and turns the depth back to 32-bit.
static RESULT M_CreateScreenTarget(
    M_TARGET *const target, const int32_t width, const int32_t height)
{
    if (m_Backend.screen_16bit) {
        const RESULT result = M_CreateTarget(target, width, height, true);
        if (Result_Log(result, LOG_LEVEL_WARNING)) {
            return OK;
        }
        LOG_WARNING("The screen stays in 32-bit color");
        m_Backend.screen_16bit = false;
    }
    return M_CreateTarget(target, width, height, false);
}

static void M_ClearDepth(void)
{
    if (m_Backend.es) {
        m_Backend.gl.clear_depthf(1.0f);
    } else {
        m_Backend.gl.clear_depth(1.0);
    }
}

static void M_ClearColor(const GFX_COLOR color)
{
    m_Backend.gl.clear_color(
        color.red / 255.0f, color.green / 255.0f, color.blue / 255.0f, 1.0f);
}

// Clears target to border, and rect of it to clear. Leaves the scissor
// test off.
static void M_ClearTarget(
    const M_TARGET *const target, const GFX_RECT rect, const GFX_COLOR border,
    const GFX_COLOR clear)
{
    const M_GL *const gl = &m_Backend.gl;
    gl->bind_framebuffer(GL_FRAMEBUFFER, target->framebuffer);
    gl->viewport(0, 0, target->width, target->height);
    gl->color_mask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl->depth_mask(GL_TRUE);
    gl->disable(GL_SCISSOR_TEST);
    M_ClearColor(border);
    M_ClearDepth();
    gl->clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl->enable(GL_SCISSOR_TEST);
    gl->scissor(rect.x, rect.y, rect.width, rect.height);
    M_ClearColor(clear);
    gl->clear(GL_COLOR_BUFFER_BIT);
    gl->disable(GL_SCISSOR_TEST);
}

static RESULT M_EnsureOutput(const int32_t width, const int32_t height)
{
    if (m_Backend.output.framebuffer != 0 && m_Backend.output.width == width
        && m_Backend.output.height == height) {
        return OK;
    }
    return M_CreateScreenTarget(&m_Backend.output, width, height);
}

// Copies the output target to the window. The targets are top-down and
// the window is bottom-up, so the copy flips it.
static void M_ShowOutput(void)
{
    const M_GL *const gl = &m_Backend.gl;
    const M_TARGET *const output = &m_Backend.output;
    gl->bind_framebuffer(GL_READ_FRAMEBUFFER, output->framebuffer);
    gl->bind_framebuffer(GL_DRAW_FRAMEBUFFER, 0);
    gl->blit_framebuffer(
        0, 0, output->width, output->height, 0, output->height, output->width,
        0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl->bind_framebuffer(GL_FRAMEBUFFER, 0);
}

static void M_EnsureIndices(const int32_t quads)
{
    if (quads <= m_Backend.index_quads) {
        return;
    }
    int32_t capacity = MAX(m_Backend.index_quads * 2, 1024);
    while (capacity < quads) {
        capacity *= 2;
    }
    m_Backend.indices = Mem_ReallocArr(
        m_Backend.indices, (size_t)capacity * 6, sizeof(uint32_t));
    for (int32_t i = 0; i < capacity; i++) {
        const uint32_t base = (uint32_t)i * 4;
        uint32_t *const quad = &m_Backend.indices[i * 6];
        quad[0] = base;
        quad[1] = base + 1;
        quad[2] = base + 3;
        quad[3] = base + 1;
        quad[4] = base + 2;
        quad[5] = base + 3;
    }
    m_Backend.gl.bind_buffer(GL_ELEMENT_ARRAY_BUFFER, m_Backend.index_buffer);
    m_Backend.gl.buffer_data(
        GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)capacity * 6 * sizeof(uint32_t),
        m_Backend.indices, GL_STATIC_DRAW);
    m_Backend.index_quads = capacity;
}

// Sets out to the span of four texture coordinates on one axis of a
// texture size texels long, from the center of the first texel it covers
// to the center of the last, and returns false when the span tiles.
static bool M_SpanTexels(
    const float coordinates[4], const int32_t size, float *const out_low,
    float *const out_high)
{
    float low = coordinates[0];
    float high = low;
    for (int32_t i = 1; i < 4; i++) {
        low = MIN(low, coordinates[i]);
        high = MAX(high, coordinates[i]);
    }
    // A quad tiles when its UVs cross from one copy of the texture into the
    // next.
    if (floorf(low) < ceilf(high) - 1.0f) {
        return false;
    }
    // A span that starts half a texel in, as the originals' sprites often
    // do, keeps its first and last texels whole. The slack keeps an edge
    // that rounding moved off a texel boundary from taking the texel past
    // it.
    const float texels = (float)size;
    const float slack = 1.0f / 1024.0f;
    const float first = (floorf(low * texels + slack) + 0.5f) / texels;
    const float last = (ceilf(high * texels - slack) - 0.5f) / texels;
    const float middle = (low + high) * 0.5f;
    *out_low = MIN(first, middle);
    *out_high = MAX(last, middle);
    return true;
}

// Sets each vertex's texel rect for a batch. The window pass magnifies, so
// it keeps each quad that does not tile inside its texels; elsewhere the
// rect is unbounded.
static void M_SetRects(
    const GFX_BATCH *const batch, const GFX_VERTEX *const vertices,
    float (*const rects)[4])
{
    const GFX_TEXTURE *const texture = batch->texture;
    const bool clamp = m_Backend.pass == GFX_PASS_WINDOW && texture != nullptr
        && GfxTexture_GetWidth(texture) > 0
        && GfxTexture_GetHeight(texture) > 0;
    for (int32_t i = 0; i < batch->count; i += 4) {
        const GFX_VERTEX *const quad = &vertices[i];
        const float u[4] = {
            quad[0].uv.x,
            quad[1].uv.x,
            quad[2].uv.x,
            quad[3].uv.x,
        };
        const float v[4] = {
            quad[0].uv.y,
            quad[1].uv.y,
            quad[2].uv.y,
            quad[3].uv.y,
        };
        float rect[4];
        if (!clamp
            || !M_SpanTexels(
                u, GfxTexture_GetWidth(texture), &rect[0], &rect[2])
            || !M_SpanTexels(
                v, GfxTexture_GetHeight(texture), &rect[1], &rect[3])) {
            rect[0] = rect[1] = -FLT_MAX;
            rect[2] = rect[3] = FLT_MAX;
        }
        for (int32_t j = 0; j < 4; j++) {
            memcpy(rects[i + j], rect, sizeof(rect));
        }
    }
}

// Scissors to view's rect, mapped from logical-screen pixels to the
// output target.
static void M_SetScissor(const GFX_PASS_VIEW *const view)
{
    const M_GL *const gl = &m_Backend.gl;
    const GFX_PASS_OUTPUT *const output = &m_Backend.pass_output;
    const long x0 =
        lroundf(view->scissor_x * output->scale_x + output->offset_x);
    const long y0 =
        lroundf(view->scissor_y * output->scale_y + output->offset_y);
    const long x1 = lroundf(
        (view->scissor_x + view->scissor_width) * output->scale_x
        + output->offset_x);
    const long y1 = lroundf(
        (view->scissor_y + view->scissor_height) * output->scale_y
        + output->offset_y);
    gl->scissor(
        (GLint)x0, (GLint)y0, (GLsizei)MAX(x1 - x0, 0),
        (GLsizei)MAX(y1 - y0, 0));
}

// Maps the positions of a view as DXVK does. The shader takes those of a
// pre-transformed view to the viewport's NDC with the extent and offset
// below, and projects the others with view_projection; the viewport, moved
// by half a pixel or by the view's offset, places them. Without float
// viewports, the map goes straight to the target, the offset included.
static void M_SetViewport(const GFX_PASS_VIEW *const view)
{
    const M_GL *const gl = &m_Backend.gl;
    const M_LOCATIONS *const at = &m_Backend.locations;
    const M_TARGET *const target = m_Backend.target;
    const GFX_PASS_OUTPUT *const output = &m_Backend.pass_output;
    if (!view->pretransformed) {
        if (gl->viewport_indexedf == nullptr) {
            gl->uniform_1i(at->transform, 0);
            gl->viewport(0, 0, target->width, target->height);
            return;
        }
        gl->uniform_1i(at->transform, 2);
        gl->uniform_matrix_4fv(
            at->view_projection, 1, GL_FALSE, &view->view_projection.m[0][0]);
        gl->uniform_2f(at->depth, view->max_z - view->min_z, view->min_z);
        const float x = view->scissor_x + view->offset_x;
        const float y = view->scissor_y + view->offset_y;
        gl->viewport_indexedf(
            0, x * output->scale_x + output->offset_x,
            y * output->scale_y + output->offset_y,
            view->scissor_width * output->scale_x,
            view->scissor_height * output->scale_y);
        return;
    }
    gl->uniform_1i(at->transform, 1);
    if (gl->viewport_indexedf == nullptr) {
        const float to_ndc_x = 2.0f / target->width;
        const float to_ndc_y = 2.0f / target->height;
        const float shift_x = 0.5f * output->scale_x + output->offset_x;
        const float shift_y = 0.5f * output->scale_y + output->offset_y;
        gl->uniform_4f(
            at->screen_map, output->scale_x * to_ndc_x,
            -output->scale_y * to_ndc_y, shift_x * to_ndc_x - 1.0f,
            1.0f - shift_y * to_ndc_y);
        gl->viewport(0, 0, target->width, target->height);
        return;
    }
    const float extent_x = 2.0f / view->scissor_width;
    const float extent_y = -2.0f / view->scissor_height;
    const float offset_x = -view->scissor_x * extent_x;
    const float offset_y = -view->scissor_y * extent_y;
    gl->uniform_4f(
        at->screen_map, extent_x, extent_y, offset_x - 1.0f, offset_y + 1.0f);
    gl->viewport_indexedf(
        0, (view->scissor_x + 0.5f) * output->scale_x + output->offset_x,
        (view->scissor_y + 0.5f) * output->scale_y + output->offset_y,
        view->scissor_width * output->scale_x,
        view->scissor_height * output->scale_y);
}

static void M_SetView(const GFX_PASS_VIEW *const view)
{
    const M_GL *const gl = &m_Backend.gl;
    const M_LOCATIONS *const at = &m_Backend.locations;
    gl->uniform_matrix_4fv(at->view, 1, GL_FALSE, &view->view.m[0][0]);
    gl->uniform_matrix_4fv(
        at->projection, 1, GL_FALSE, &view->projection.m[0][0]);
    const int32_t fog_mode = view->fog.mode == GFX_FOG_PER_PIXEL ? 2 : 1;
    gl->uniform_1i(at->fog, view->fog.enabled ? fog_mode : 0);
    gl->uniform_2f(at->fog_range, view->fog.begin, view->fog.end);
    gl->uniform_3f(
        at->fog_color, view->fog.color.red / 255.0f,
        view->fog.color.green / 255.0f, view->fog.color.blue / 255.0f);
    M_SetScissor(view);
    M_SetViewport(view);
}

static void M_SetState(const GFX_STATE *const state, GFX_TEXTURE *const texture)
{
    const M_GL *const gl = &m_Backend.gl;
    const M_LOCATIONS *const at = &m_Backend.locations;
    switch (state->blend) {
    case GFX_BLEND_NONE:
        gl->disable(GL_BLEND);
        break;
    case GFX_BLEND_ALPHA:
        gl->enable(GL_BLEND);
        gl->blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        break;
    case GFX_BLEND_ADD:
        gl->enable(GL_BLEND);
        gl->blend_func(GL_SRC_ALPHA, GL_ONE);
        break;
    }
    if (state->depth_test == GFX_DEPTH_OFF) {
        gl->disable(GL_DEPTH_TEST);
    } else {
        gl->enable(GL_DEPTH_TEST);
        gl->depth_func(
            state->depth_test == GFX_DEPTH_ALWAYS ? GL_ALWAYS : GL_LEQUAL);
    }
    gl->depth_mask(state->depth_write ? GL_TRUE : GL_FALSE);
    gl->uniform_1i(at->color_add, state->color_op == GFX_COLOR_ADD ? 1 : 0);
    gl->uniform_1i(at->alpha_ref, state->alpha_ref);
    gl->uniform_1i(at->factor_color, state->factor_color ? 1 : 0);
    const M_TEXTURE *const handle =
        texture != nullptr ? GfxTexture_GetHandle(texture) : nullptr;
    const bool textured = handle != nullptr;
    gl->uniform_1i(at->textured, textured ? 1 : 0);
    // Only an indexed texture has a palette.
    const bool indexed = textured && handle->palette != 0;
    gl->uniform_1i(at->indexed, indexed ? 1 : 0);
    gl->active_texture(GL_TEXTURE1);
    gl->bind_texture(GL_TEXTURE_2D, indexed ? handle->palette : 0);
    gl->bind_sampler(1, m_Backend.samplers[0]);
    gl->active_texture(GL_TEXTURE0);
    gl->bind_texture(GL_TEXTURE_2D, textured ? handle->pixels : 0);
    // The output's filter samples what the window pass magnifies, as when it
    // scales the screen, so a sprite's edge never blends with the texels
    // past it. Indexed textures always sample their nearest index.
    const bool smooth = !indexed && m_Backend.pass == GFX_PASS_WINDOW
        && m_Backend.pass_output.filter == GFX_FILTER_LINEAR;
    const bool linear = !indexed && state->filter == GFX_FILTER_LINEAR;
    const bool linear_mag = m_Backend.pass == GFX_PASS_WINDOW ? smooth : linear;
    const int32_t sampler = (state->repeat ? M_SAMPLER_REPEAT : 0)
        | (linear || smooth ? M_SAMPLER_LINEAR_MIN : 0)
        | (linear_mag ? M_SAMPLER_LINEAR_MAG : 0);
    gl->bind_sampler(0, m_Backend.samplers[sampler]);
    // Smooth scaling filters the window pass by alpha, so that the color of
    // a transparent texel never shows at the edge of what is drawn.
    gl->uniform_1i(at->premultiplied, smooth ? 1 : 0);
    gl->uniform_1i(at->repeat, state->repeat ? 1 : 0);
}

static RESULT M_Init(
    SDL_Window *const window, const int32_t width, const int32_t height)
{
    FAIL_IF(SDL_GL_GetCurrentContext() == nullptr, "No current OpenGL context");
    memset(&m_Backend, 0, sizeof(m_Backend));
    MUST(M_LoadFunctions());
    const M_GL *const gl = &m_Backend.gl;
    const char *const version = (const char *)gl->get_string(GL_VERSION);
    FAIL_IF(version == nullptr, "Cannot read the OpenGL version");
    m_Backend.es = strstr(version, "OpenGL ES") != nullptr;
    FAIL_IF(
        m_Backend.es ? gl->clear_depthf == nullptr : gl->clear_depth == nullptr,
        "Cannot load the OpenGL depth clear");
    LOG_INFO(
        "OpenGL %s, %s", version, (const char *)gl->get_string(GL_RENDERER));
    M_LoadClipControl(version);
    // Makes clip-space depth run from 0 to 1, as Direct3D's and DXVK's.
    if (gl->clip_control != nullptr) {
        gl->clip_control(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
        m_Backend.depth_zero_to_one = true;
    }
    LOG_INFO(
        "OpenGL depth runs from %s",
        m_Backend.depth_zero_to_one ? "0 to 1" : "-1 to 1");
    MUST(M_CreateProgram());
    gl->gen_vertex_arrays(1, &m_Backend.vertex_array);
    gl->bind_vertex_array(m_Backend.vertex_array);
    gl->gen_buffers(1, &m_Backend.vertex_buffer);
    gl->gen_buffers(1, &m_Backend.index_buffer);
    gl->bind_buffer(GL_ARRAY_BUFFER, m_Backend.vertex_buffer);
    gl->enable_vertex_attrib_array(0);
    gl->vertex_attrib_pointer(
        0, 3, GL_FLOAT, GL_FALSE, sizeof(GFX_VERTEX),
        (const void *)offsetof(GFX_VERTEX, position));
    gl->enable_vertex_attrib_array(1);
    gl->vertex_attrib_pointer(
        1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GFX_VERTEX),
        (const void *)offsetof(GFX_VERTEX, color));
    gl->enable_vertex_attrib_array(2);
    gl->vertex_attrib_pointer(
        2, 2, GL_FLOAT, GL_FALSE, sizeof(GFX_VERTEX),
        (const void *)offsetof(GFX_VERTEX, uv));
    gl->gen_buffers(1, &m_Backend.rect_buffer);
    gl->bind_buffer(GL_ARRAY_BUFFER, m_Backend.rect_buffer);
    gl->enable_vertex_attrib_array(3);
    gl->vertex_attrib_pointer(
        3, 4, GL_FLOAT, GL_FALSE, sizeof(*m_Backend.rects), nullptr);
    gl->gen_buffers(1, &m_Backend.number_buffer);
    gl->bind_buffer(GL_ARRAY_BUFFER, m_Backend.number_buffer);
    gl->vertex_attrib_ipointer(
        4, 1, GL_UNSIGNED_INT, sizeof(uint32_t), nullptr);
    gl->vertex_attrib_i4ui(4, 0, 0, 0, 0);
    gl->gen_textures(1, &m_Backend.table);
    gl->active_texture(GL_TEXTURE0 + M_TABLE_UNIT);
    gl->bind_texture(GL_TEXTURE_2D, m_Backend.table);
    gl->tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl->tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl->tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    gl->tex_image_2d(
        GL_TEXTURE_2D, 0, GL_RGBA32F, M_TABLE_WIDTH, 1, 0, GL_RGBA, GL_FLOAT,
        nullptr);
    gl->active_texture(GL_TEXTURE0);
    m_Backend.table_rows = 1;
    gl->bind_buffer(GL_ELEMENT_ARRAY_BUFFER, m_Backend.index_buffer);
    M_EnsureIndices(1024);
    gl->gen_samplers(M_SAMPLER_COUNT, m_Backend.samplers);
    for (int32_t i = 0; i < M_SAMPLER_COUNT; i++) {
        const GLint wrap =
            (i & M_SAMPLER_REPEAT) != 0 ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        gl->sampler_parameteri(
            m_Backend.samplers[i], GL_TEXTURE_MIN_FILTER,
            (i & M_SAMPLER_LINEAR_MIN) != 0 ? GL_LINEAR : GL_NEAREST);
        gl->sampler_parameteri(
            m_Backend.samplers[i], GL_TEXTURE_MAG_FILTER,
            (i & M_SAMPLER_LINEAR_MAG) != 0 ? GL_LINEAR : GL_NEAREST);
        gl->sampler_parameteri(m_Backend.samplers[i], GL_TEXTURE_WRAP_S, wrap);
        gl->sampler_parameteri(m_Backend.samplers[i], GL_TEXTURE_WRAP_T, wrap);
    }
    gl->pixel_storei(GL_UNPACK_ALIGNMENT, 1);
    gl->pixel_storei(GL_PACK_ALIGNMENT, 1);
    gl->active_texture(GL_TEXTURE0);
    m_Backend.screen_16bit = false;
    return M_CreateTarget(&m_Backend.screen, width, height, false);
}

static void M_Shutdown(void)
{
    const M_GL *const gl = &m_Backend.gl;
    M_FreeTarget(&m_Backend.screen);
    M_FreeTarget(&m_Backend.output);
    M_FreeTarget(&m_Backend.history);
    gl->delete_samplers(M_SAMPLER_COUNT, m_Backend.samplers);
    gl->delete_buffers(1, &m_Backend.vertex_buffer);
    gl->delete_buffers(1, &m_Backend.index_buffer);
    gl->delete_buffers(1, &m_Backend.rect_buffer);
    gl->delete_buffers(1, &m_Backend.number_buffer);
    gl->delete_textures(1, &m_Backend.table);
    gl->delete_vertex_arrays(1, &m_Backend.vertex_array);
    gl->delete_program(m_Backend.program);
    Mem_Free(m_Backend.indices);
    Mem_Free(m_Backend.rects);
    memset(&m_Backend, 0, sizeof(m_Backend));
}

static RESULT M_CreatePixels(
    const int32_t width, const int32_t height, const uint8_t *const pixels,
    const bool indexed, void **const out)
{
    const M_GL *const gl = &m_Backend.gl;
    GLuint texture = 0;
    gl->gen_textures(1, &texture);
    FAIL_IF(texture == 0, "Cannot create a texture");
    gl->bind_texture(GL_TEXTURE_2D, texture);
    gl->tex_image_2d(
        GL_TEXTURE_2D, 0, indexed ? GL_R8 : GL_RGBA8, width, height, 0,
        indexed ? GL_RED : GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    gl->tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl->tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl->tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    M_TEXTURE *const handle = Mem_AllocZ(sizeof(*handle));
    handle->pixels = texture;
    *out = handle;
    return OK;
}

static RESULT M_CreateTexture(
    const int32_t width, const int32_t height, const uint8_t *const pixels,
    void **const out)
{
    return M_CreatePixels(width, height, pixels, false, out);
}

static RESULT M_CreateIndexed(
    const int32_t width, const int32_t height, void **const out)
{
    uint8_t *const indices = Mem_AllocZ((size_t)width * (size_t)height);
    const RESULT result = M_CreatePixels(width, height, indices, true, out);
    Mem_Free(indices);
    if (!IS_OK(result)) {
        return result;
    }
    M_TEXTURE *const texture = *out;
    const M_GL *const gl = &m_Backend.gl;
    gl->gen_textures(1, &texture->palette);
    if (texture->palette == 0) {
        gl->delete_textures(1, &texture->pixels);
        Mem_Free(texture);
        *out = nullptr;
        return FAIL("Cannot create a palette texture");
    }
    const GFX_COLOR colors[256] = {};
    gl->bind_texture(GL_TEXTURE_2D, texture->palette);
    gl->tex_image_2d(
        GL_TEXTURE_2D, 0, GL_RGBA8, 256, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE,
        colors);
    gl->tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl->tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl->tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    return OK;
}

static void M_UploadIndices(
    void *const handle, const GFX_RECT rect, const uint8_t *const indices)
{
    const M_GL *const gl = &m_Backend.gl;
    gl->bind_texture(GL_TEXTURE_2D, ((M_TEXTURE *)handle)->pixels);
    gl->tex_sub_image_2d(
        GL_TEXTURE_2D, 0, rect.x, rect.y, rect.width, rect.height, GL_RED,
        GL_UNSIGNED_BYTE, indices);
}

static void M_UploadPalette(
    void *const handle, const int32_t first, const int32_t count,
    const GFX_COLOR *const colors)
{
    const M_GL *const gl = &m_Backend.gl;
    gl->bind_texture(GL_TEXTURE_2D, ((M_TEXTURE *)handle)->palette);
    gl->tex_sub_image_2d(
        GL_TEXTURE_2D, 0, first, 0, count, 1, GL_RGBA, GL_UNSIGNED_BYTE,
        colors);
}

static void M_UploadTexture(
    void *const handle, const GFX_RECT rect, const IMAGE *const image)
{
    const M_GL *const gl = &m_Backend.gl;
    gl->bind_texture(GL_TEXTURE_2D, ((M_TEXTURE *)handle)->pixels);
    gl->tex_sub_image_2d(
        GL_TEXTURE_2D, 0, rect.x, rect.y, rect.width, rect.height, GL_RGBA,
        GL_UNSIGNED_BYTE, image->pixels);
}

static void M_FreeTexture(void *const handle)
{
    M_TEXTURE *const texture = handle;
    m_Backend.gl.delete_textures(1, &texture->pixels);
    m_Backend.gl.delete_textures(1, &texture->palette);
    Mem_Free(texture);
}

static void M_BeginPass(
    const GFX_PASS pass, const GFX_COLOR clear,
    const GFX_PASS_OUTPUT *const output, const GFX_KEEP keep)
{
    const M_GL *const gl = &m_Backend.gl;
    if (pass == GFX_PASS_WINDOW
        && !Result_Log(
            M_EnsureOutput(output->width, output->height), LOG_LEVEL_ERROR)) {
        m_Backend.target = nullptr;
        return;
    }
    M_TARGET *const target =
        pass == GFX_PASS_SCREEN ? &m_Backend.screen : &m_Backend.output;
    m_Backend.target = target;
    m_Backend.pass = pass;
    m_Backend.pass_output = *output;
    if (pass == GFX_PASS_SCREEN) {
        // The shader never reads record 0.
        m_Backend.uploaded = 1;
    }
    if (pass == GFX_PASS_SCREEN && keep != GFX_KEEP_NOTHING && target->drawn) {
        M_TARGET *const history = &m_Backend.history;
        if (history->framebuffer == 0
            && !Result_Log(
                M_CreateTarget(history, target->width, target->height, false),
                LOG_LEVEL_ERROR)) {
            m_Backend.target = nullptr;
            return;
        }
        gl->disable(GL_SCISSOR_TEST);
        gl->color_mask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl->bind_framebuffer(GL_READ_FRAMEBUFFER, target->framebuffer);
        gl->bind_framebuffer(GL_DRAW_FRAMEBUFFER, history->framebuffer);
        gl->blit_framebuffer(
            0, 0, target->width, target->height, 0, 0, target->width,
            target->height, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT,
            GL_NEAREST);
        history->drawn = true;
    }
    M_ClearTarget(target, output->rect, output->border, clear);
    if (keep != GFX_KEEP_NOTHING && m_Backend.history.drawn) {
        const M_TARGET *const history = &m_Backend.history;
        const GFX_RECT rect = output->rect;
        gl->bind_framebuffer(GL_READ_FRAMEBUFFER, history->framebuffer);
        gl->bind_framebuffer(GL_DRAW_FRAMEBUFFER, target->framebuffer);
        gl->blit_framebuffer(
            0, 0, history->width, history->height, rect.x, rect.y,
            rect.x + rect.width, rect.y + rect.height, GL_COLOR_BUFFER_BIT,
            output->filter == GFX_FILTER_LINEAR ? GL_LINEAR : GL_NEAREST);
        if (keep == GFX_KEEP_COLOR_AND_DEPTH) {
            // Depth copies only from the nearest sample.
            gl->blit_framebuffer(
                0, 0, history->width, history->height, rect.x, rect.y,
                rect.x + rect.width, rect.y + rect.height, GL_DEPTH_BUFFER_BIT,
                GL_NEAREST);
        }
        gl->bind_framebuffer(GL_FRAMEBUFFER, target->framebuffer);
    }
    gl->color_mask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    gl->enable(GL_SCISSOR_TEST);
    gl->use_program(m_Backend.program);
    gl->bind_vertex_array(m_Backend.vertex_array);
    gl->uniform_4f(
        m_Backend.locations.output, 2.0f * output->scale_x / target->width,
        2.0f * output->scale_y / target->height,
        2.0f * output->offset_x / target->width - 1.0f,
        2.0f * output->offset_y / target->height - 1.0f);
}

// Uploads the rows of the object table that hold records not uploaded yet,
// growing it first to hold every record of the tick.
static void M_UploadRecords(const GFX_PASS_OBJECTS *const objects)
{
    if (objects->count <= m_Backend.uploaded) {
        return;
    }
    const M_GL *const gl = &m_Backend.gl;
    const int32_t rows =
        (objects->count + M_RECORDS_PER_ROW - 1) / M_RECORDS_PER_ROW;
    int32_t row = m_Backend.uploaded / M_RECORDS_PER_ROW;
    gl->active_texture(GL_TEXTURE0 + M_TABLE_UNIT);
    if (rows > m_Backend.table_rows) {
        while (m_Backend.table_rows < rows) {
            m_Backend.table_rows *= 2;
        }
        gl->tex_image_2d(
            GL_TEXTURE_2D, 0, GL_RGBA32F, M_TABLE_WIDTH, m_Backend.table_rows,
            0, GL_RGBA, GL_FLOAT, nullptr);
        row = 0;
    }
    for (; row < rows; row++) {
        const int32_t first = row * M_RECORDS_PER_ROW;
        const int32_t count = MIN(M_RECORDS_PER_ROW, objects->count - first);
        gl->tex_sub_image_2d(
            GL_TEXTURE_2D, 0, 0, row, count * M_RECORD_TEXELS, 1, GL_RGBA,
            GL_FLOAT, &objects->records[first]);
    }
    gl->active_texture(GL_TEXTURE0);
    m_Backend.uploaded = objects->count;
}

// Gives the vertices from first on, count of them, their record numbers,
// or 0 when objects is nullptr.
static void M_SetNumbers(
    const GFX_PASS_OBJECTS *const objects, const int32_t first,
    const int32_t count)
{
    const M_GL *const gl = &m_Backend.gl;
    if (objects == nullptr) {
        gl->disable_vertex_attrib_array(4);
        return;
    }
    M_UploadRecords(objects);
    gl->bind_buffer(GL_ARRAY_BUFFER, m_Backend.number_buffer);
    gl->buffer_data(
        GL_ARRAY_BUFFER, (GLsizeiptr)count * (GLsizeiptr)sizeof(uint32_t),
        objects->numbers + first, GL_STREAM_DRAW);
    gl->enable_vertex_attrib_array(4);
}

static void M_Draw(
    const GFX_PASS_VIEW *const views, const GFX_BATCH *const batches,
    const int32_t batch_count, const GFX_VERTEX *const vertices,
    const GFX_PASS_OBJECTS *const objects)
{
    if (m_Backend.target == nullptr || batch_count <= 0) {
        return;
    }
    const M_GL *const gl = &m_Backend.gl;
    const int32_t first = batches[0].first;
    const GFX_BATCH *const last = &batches[batch_count - 1];
    const int32_t count = last->first + last->count - first;
    M_EnsureIndices(count / 4);
    gl->bind_buffer(GL_ARRAY_BUFFER, m_Backend.vertex_buffer);
    gl->buffer_data(
        GL_ARRAY_BUFFER, (GLsizeiptr)count * (GLsizeiptr)sizeof(GFX_VERTEX),
        vertices + first, GL_STREAM_DRAW);
    if (count > m_Backend.rect_quads * 4) {
        m_Backend.rect_quads = MAX(m_Backend.rect_quads * 2, count / 4);
        m_Backend.rects = Mem_ReallocArr(
            m_Backend.rects, (size_t)m_Backend.rect_quads * 4,
            sizeof(*m_Backend.rects));
    }
    for (int32_t i = 0; i < batch_count; i++) {
        M_SetRects(
            &batches[i], vertices + batches[i].first,
            m_Backend.rects + (batches[i].first - first));
    }
    gl->bind_buffer(GL_ARRAY_BUFFER, m_Backend.rect_buffer);
    gl->buffer_data(
        GL_ARRAY_BUFFER,
        (GLsizeiptr)count * (GLsizeiptr)sizeof(*m_Backend.rects),
        m_Backend.rects, GL_STREAM_DRAW);
    M_SetNumbers(objects, first, count);
    gl->bind_buffer(GL_ELEMENT_ARRAY_BUFFER, m_Backend.index_buffer);
    int32_t view = -1;
    for (int32_t i = 0; i < batch_count; i++) {
        const GFX_BATCH *const batch = &batches[i];
        if (batch->view != view) {
            view = batch->view;
            M_SetView(&views[view]);
        }
        M_SetState(&batch->state, batch->texture);
        gl->draw_elements(
            GL_TRIANGLES, batch->count / 4 * 6, GL_UNSIGNED_INT,
            (const void *)((uintptr_t)(batch->first - first) / 4 * 6
                           * sizeof(uint32_t)));
    }
}

static void M_Clear(
    const uint32_t flags, const GFX_COLOR color,
    const GFX_PASS_VIEW *const view)
{
    if (m_Backend.target == nullptr) {
        return;
    }
    const M_GL *const gl = &m_Backend.gl;
    M_SetScissor(view);
    GLbitfield bits = 0;
    if (flags & GFX_CLEAR_COLOR) {
        M_ClearColor(color);
        bits |= GL_COLOR_BUFFER_BIT;
    }
    if (flags & GFX_CLEAR_DEPTH) {
        gl->depth_mask(GL_TRUE);
        M_ClearDepth();
        bits |= GL_DEPTH_BUFFER_BIT;
    }
    if (bits != 0) {
        gl->clear(bits);
    }
}

static void M_EndPass(void)
{
    if (m_Backend.target == nullptr) {
        return;
    }
    m_Backend.target->drawn = true;
    const M_GL *const gl = &m_Backend.gl;
    gl->disable(GL_SCISSOR_TEST);
    gl->color_mask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    if (m_Backend.pass == GFX_PASS_WINDOW) {
        M_ShowOutput();
    }
    gl->bind_framebuffer(GL_FRAMEBUFFER, 0);
    m_Backend.target = nullptr;
}

static void M_BlitScreen(const GFX_PASS_OUTPUT *const output)
{
    if (!Result_Log(
            M_EnsureOutput(output->width, output->height), LOG_LEVEL_ERROR)) {
        return;
    }
    const M_GL *const gl = &m_Backend.gl;
    M_ClearTarget(
        &m_Backend.output, output->rect, output->border, output->border);
    const GFX_RECT rect = output->rect;
    gl->bind_framebuffer(GL_READ_FRAMEBUFFER, m_Backend.screen.framebuffer);
    gl->bind_framebuffer(GL_DRAW_FRAMEBUFFER, m_Backend.output.framebuffer);
    gl->blit_framebuffer(
        0, 0, m_Backend.screen.width, m_Backend.screen.height, rect.x, rect.y,
        rect.x + rect.width, rect.y + rect.height, GL_COLOR_BUFFER_BIT,
        output->filter == GFX_FILTER_LINEAR ? GL_LINEAR : GL_NEAREST);
    m_Backend.output.drawn = true;
    M_ShowOutput();
}

static RESULT M_ReadPixels(
    const GFX_PASS pass, const ALLOCATOR *const allocator, IMAGE *const out)
{
    const M_TARGET *const target =
        pass == GFX_PASS_SCREEN ? &m_Backend.screen : &m_Backend.output;
    FAIL_IF(
        !target->drawn && m_Backend.target != target,
        "Nothing is drawn to read back");
    const M_GL *const gl = &m_Backend.gl;
    if (out->width != target->width || out->height != target->height
        || out->pixels == nullptr) {
        Image_Free(out);
        *out = Image_Create(target->width, target->height, allocator);
    }
    gl->bind_framebuffer(GL_READ_FRAMEBUFFER, target->framebuffer);
    gl->read_pixels(
        0, 0, target->width, target->height, GL_RGBA, GL_UNSIGNED_BYTE,
        out->pixels);
    gl->bind_framebuffer(
        GL_FRAMEBUFFER,
        m_Backend.target != nullptr ? m_Backend.target->framebuffer : 0);
    const GLenum error = gl->get_error();
    if (error != GL_NO_ERROR) {
        Image_Free(out);
        return FAIL("Cannot read back pixels: OpenGL error 0x%x", error);
    }
    return OK;
}

static bool M_TakesObjects(void)
{
    return m_Backend.gl.viewport_indexedf != nullptr;
}

static RESULT M_SetScreen16Bit(const bool on)
{
    const int32_t width = m_Backend.screen.width;
    const int32_t height = m_Backend.screen.height;
    m_Backend.screen_16bit = on;
    M_FreeTarget(&m_Backend.output);
    M_FreeTarget(&m_Backend.history);
    return M_CreateScreenTarget(&m_Backend.screen, width, height);
}

static const GFX_BACKEND m_GlBackend = {
    .init = M_Init,
    .shutdown = M_Shutdown,
    .create_texture = M_CreateTexture,
    .create_indexed = M_CreateIndexed,
    .upload_indices = M_UploadIndices,
    .upload_palette = M_UploadPalette,
    .upload_texture = M_UploadTexture,
    .free_texture = M_FreeTexture,
    .begin_pass = M_BeginPass,
    .draw = M_Draw,
    .clear = M_Clear,
    .end_pass = M_EndPass,
    .blit_screen = M_BlitScreen,
    .read_pixels = M_ReadPixels,
    .set_screen_16bit = M_SetScreen16Bit,
    .takes_objects = M_TakesObjects,
};

RESULT Gfx_Init(
    SDL_Window *const window, const int32_t width, const int32_t height)
{
    return Gfx_InitBackend(&m_GlBackend, window, width, height);
}
