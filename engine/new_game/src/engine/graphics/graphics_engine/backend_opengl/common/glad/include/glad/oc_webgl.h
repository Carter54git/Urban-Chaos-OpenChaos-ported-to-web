// Web build: WebGL2 (OpenGL ES 3.0) in place of the GLAD desktop GL 4.1 loader.
// The renderer is written against desktop GL; the few calls WebGL2 lacks are
// intercepted below:
//   - GL_BGRA uploads are swapped to RGBA on the CPU;
//   - GL_TEXTURE_SWIZZLE_* (R,R,R,R) is emulated by expanding the next GL_RED
//     upload of that texture to RGBA;
//   - GL_TEXTURE_LOD_BIAS / anisotropy parameters are dropped;
//   - unsized GL_DEPTH_COMPONENT textures become GL_DEPTH_COMPONENT24.
#pragma once

#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef void (*GLADapiproc)(void);
typedef GLADapiproc (*GLADloadfunc)(const char* name);

#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif
#ifndef GL_TEXTURE_LOD_BIAS
#define GL_TEXTURE_LOD_BIAS 0x8501
#endif
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#define OC_GL_MAX_ANISOTROPY_QUERY 0x84FF

static inline int gladLoadGL(GLADloadfunc) { return 1; }

// Texture whose next GL_RED upload must be replicated into all four channels.
static GLint oc_gl_swizzle_red_tex = 0;

static inline GLint oc_gl_bound_tex2d()
{
    GLint t = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &t);
    return t;
}

// Repacks `src` (w x h, `in_bpp` bytes per pixel, honouring the current
// UNPACK_ROW_LENGTH / UNPACK_ALIGNMENT) into a tight RGBA8 buffer.
static inline uint8_t* oc_gl_repack_rgba(const void* src, GLsizei w, GLsizei h, int in_bpp, bool bgra)
{
    GLint row_len = 0, align = 4;
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &row_len);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    size_t stride = (size_t)(row_len > 0 ? row_len : w) * in_bpp;
    stride = (stride + align - 1) / align * align;

    uint8_t* out = (uint8_t*)malloc((size_t)w * h * 4);
    const uint8_t* s = (const uint8_t*)src;
    for (GLsizei y = 0; y < h; y++) {
        const uint8_t* row = s + stride * y;
        uint8_t* o = out + (size_t)w * 4 * y;
        for (GLsizei x = 0; x < w; x++, o += 4) {
            if (in_bpp == 1) {
                o[0] = o[1] = o[2] = o[3] = row[x];
            } else {
                const uint8_t* p = row + x * 4;
                o[0] = bgra ? p[2] : p[0];
                o[1] = p[1];
                o[2] = bgra ? p[0] : p[2];
                o[3] = p[3];
            }
        }
    }
    return out;
}

// Uploads a tight RGBA8 buffer with default unpack state, then restores it.
template <typename F>
static inline void oc_gl_with_tight_unpack(F upload)
{
    GLint row_len = 0, align = 4;
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &row_len);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    upload();
    glPixelStorei(GL_UNPACK_ROW_LENGTH, row_len);
    glPixelStorei(GL_UNPACK_ALIGNMENT, align);
}

static inline void oc_glTexImage2D(GLenum target, GLint level, GLint internal, GLsizei w, GLsizei h,
    GLint border, GLenum format, GLenum type, const void* pixels)
{
    if (internal == GL_DEPTH_COMPONENT && type == GL_UNSIGNED_INT)
        internal = GL_DEPTH_COMPONENT24;

    bool expand_red = format == GL_RED && oc_gl_swizzle_red_tex != 0 && oc_gl_bound_tex2d() == oc_gl_swizzle_red_tex;
    if (format == GL_BGRA || expand_red) {
        if (expand_red)
            oc_gl_swizzle_red_tex = 0;
        if (!pixels) {
            glTexImage2D(target, level, GL_RGBA8, w, h, border, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            return;
        }
        uint8_t* rgba = oc_gl_repack_rgba(pixels, w, h, expand_red ? 1 : 4, !expand_red);
        oc_gl_with_tight_unpack([&] {
            glTexImage2D(target, level, GL_RGBA8, w, h, border, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        });
        free(rgba);
        return;
    }
    glTexImage2D(target, level, internal, w, h, border, format, type, pixels);
}

static inline void oc_glTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h,
    GLenum format, GLenum type, const void* pixels)
{
    if (format == GL_BGRA && pixels) {
        uint8_t* rgba = oc_gl_repack_rgba(pixels, w, h, 4, true);
        oc_gl_with_tight_unpack([&] {
            glTexSubImage2D(target, level, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        });
        free(rgba);
        return;
    }
    glTexSubImage2D(target, level, x, y, w, h, format, type, pixels);
}

static inline void oc_glTexParameteri(GLenum target, GLenum pname, GLint param)
{
    if (pname == 0x8E42 || pname == 0x8E43 || pname == 0x8E44 || pname == 0x8E45) { // GL_TEXTURE_SWIZZLE_R..A
        if (param == GL_RED)
            oc_gl_swizzle_red_tex = oc_gl_bound_tex2d();
        return;
    }
    glTexParameteri(target, pname, param);
}

static inline void oc_glTexParameterf(GLenum target, GLenum pname, GLfloat param)
{
    if (pname == GL_TEXTURE_LOD_BIAS || pname == GL_TEXTURE_MAX_ANISOTROPY_EXT || pname == OC_GL_MAX_ANISOTROPY_QUERY)
        return;
    glTexParameterf(target, pname, param);
}

#ifndef GL_TEXTURE_SWIZZLE_R
#define GL_TEXTURE_SWIZZLE_R 0x8E42
#define GL_TEXTURE_SWIZZLE_G 0x8E43
#define GL_TEXTURE_SWIZZLE_B 0x8E44
#define GL_TEXTURE_SWIZZLE_A 0x8E45
#endif

#define glTexImage2D oc_glTexImage2D
#define glTexSubImage2D oc_glTexSubImage2D
#define glTexParameteri oc_glTexParameteri
#define glTexParameterf oc_glTexParameterf
