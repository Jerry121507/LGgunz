// Text Rendering Bridge
// Renders text using the browser's Canvas 2D API and uploads to WebGL textures.
// Separated from d3d9.cpp as this is application-specific, not part of the D3D9 wrapper.

#include "wasm-d3d9-wrapper/d3d9.h"
#include <emscripten.h>

// Accessor functions provided by d3d9.cpp
extern "C" {
    void D3D9_GetTextureInfo(IDirect3DTexture9* pTex, unsigned int* gl_id, unsigned int* w, unsigned int* h);
    void D3D9_InvalidateTextureCache();
}

// JS Helper to Measure Text
EM_JS(int, js_measure_text, (const char* text, const char* fontName, int fontSize, int bold, int italic), {
    var txt = UTF8ToString(text);
    var font = UTF8ToString(fontName);
    var cvs = document.createElement('canvas'); // Minimal canvas for measurement
    var ctx = cvs.getContext('2d');
    var fontStr = (bold ? "bold " : "") + (italic ? "italic " : "") + fontSize + "px " + font;
    ctx.font = fontStr;
    var width = ctx.measureText(txt).width;
    return width;
});

// JS Helper to Render Text to Texture
EM_JS(void, js_upload_text_texture, (int textureId, int w, int h, const char* text, const char* fontName, int fontSize, int bold, int italic, int colorArg1, int outlineStyle), {
    var txt = UTF8ToString(text);
    var font = UTF8ToString(fontName);

    // Quality improvement: Render at 2x resolution
    var oversample = 2.0;
    var sw = Math.ceil(w * oversample);
    var sh = Math.ceil(h * oversample);

    var cvs = document.createElement('canvas');
    cvs.width = sw;
    cvs.height = sh;

    var ctx = cvs.getContext('2d');

    // Save state and scale for logical drawing
    ctx.save();
    ctx.scale(oversample, oversample);

    // Font settings
    var fontStr = (bold ? "bold " : "") + (italic ? "italic " : "") + fontSize + "px " + font;
    ctx.font = fontStr;
    ctx.textBaseline = 'top';

    // Color (ColorArg1 is ARGB)
    var a = (colorArg1 >>> 24) & 0xFF;
    var r = (colorArg1 >> 16) & 0xFF;
    var g = (colorArg1 >> 8) & 0xFF;
    var b = (colorArg1) & 0xFF;

    if (outlineStyle > 0) {
        ctx.strokeStyle = 'black';
        ctx.lineWidth = 2;
        ctx.lineJoin = 'round';
        ctx.strokeText(txt, 0, 0);
    }

    ctx.fillStyle = "rgba(" + r + "," + g + "," + b + "," + (a/255.0) + ")";

    // Sub-pixel fattening: Add a very thin stroke of the same color to increase presence
    ctx.strokeStyle = ctx.fillStyle;
    ctx.lineWidth = 0.5; // Adjusted for 2x super-sampling
    ctx.strokeText(txt, 0, 0);

    ctx.fillText(txt, 0, 0);
    ctx.restore();

    // Upload to WebGL
    // Use bracket notation for Module['ctx'] to prevent Closure Compiler renaming in release builds.
    // GL.currentContext.GLctx is the correct property in current Emscripten (GL.currentContext.GL is deprecated).
    var gl = Module['ctx'] || (typeof GL !== 'undefined' && GL.currentContext ? GL.currentContext.GLctx : null);

    if (gl) {
        var webGLTex = GL.textures[textureId];
        if (webGLTex) {
            gl.bindTexture(gl.TEXTURE_2D, webGLTex);
            gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
            gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, cvs);
        }
    }
});

extern "C" {
    int D3D9_MeasureText(const char* text, const char* fontName, int fontSize, bool bold, bool italic) {
        return js_measure_text(text, fontName, fontSize, (int)bold, (int)italic);
    }

    void D3D9_UploadTextToTexture(LPDIRECT3DTEXTURE9 pTexture, const char* text, const char* fontName, int fontSize, bool bold, bool italic, int color, int outline) {
        if (!pTexture) return;
        unsigned int gl_id = 0, w = 0, h = 0;
        D3D9_GetTextureInfo(pTexture, &gl_id, &w, &h);
        if (gl_id) {
            js_upload_text_texture(gl_id, w, h, text, fontName, fontSize, (int)bold, (int)italic, color, outline);
            // JS code binds texture directly, invalidate d3d9 wrapper caches
            D3D9_InvalidateTextureCache();
        }
    }
}
