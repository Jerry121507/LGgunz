#ifdef DEBUG_TEXTURE_TEST

#include "stdafx.h"
#include "RealSpace2.h"
#include "RBaseTexture.h"
#include "MDebug.h"
#include <emscripten.h>


// Debug: Test MRS texture loading and rendering
// This module is designed to be easily removed after debugging

using namespace RealSpace2;

namespace DebugTextureTest {

static RBaseTexture* g_pDebugTexture = nullptr;
static bool g_bInitialized = false;
static bool g_bLoadAttempted = false;
static bool g_force_central_solid = true; // debug: force drawing simple solid shapes

void Initialize()
{
    if (g_bInitialized) return;
    
    EM_ASM({ console.log('[DebugTextureTest] Initializing...'); });
    
    // Ensure RealSpace2 is initialized
    if (RGetDevice() == nullptr) {
        EM_ASM({ console.log('[DebugTextureTest] RealSpace2 device not ready, skipping'); });
        return;
    }
    
    EM_ASM({ console.log('[DebugTextureTest] RealSpace2 device is ready'); });
    g_bInitialized = true;
}

void LoadTexture()
{
    if (g_bLoadAttempted) return;
    g_bLoadAttempted = true;
    
    EM_ASM({ console.log('[DebugTextureTest] Attempting to load texture from MRS...'); });
    
    // Try to load a simple texture from Interface/Default.mrs
    const char* texturePath = "Interface/cursor0000.png";
    
    EM_ASM({ 
        console.log('[DebugTextureTest] Loading texture: ' + UTF8ToString($0)); 
    }, texturePath);
    
    // Use RealSpace2 texture manager
    g_pDebugTexture = RCreateBaseTexture(texturePath, RTextureType::Etc);
    
    if (g_pDebugTexture) {
        EM_ASM({ 
            console.log('[DebugTextureTest] ✅ Texture loaded successfully!'); 
        });
    } else {
        EM_ASM({ 
            console.log('[DebugTextureTest] ❌ Failed to load texture'); 
        });
    }
}

void Render()
{
    if (!g_bInitialized) {
        Initialize();
        return;
    }
    
    if (!g_bLoadAttempted) {
        LoadTexture();
    }
    
    if (g_force_central_solid || !g_pDebugTexture) {
        // Draw a colored quad to verify rendering works at all
        static bool logged = false;
        if (!logged) {
            EM_ASM({ console.log('[DebugTextureTest] No texture, drawing colored quad instead'); });
            logged = true;
        }
        
        RGetDevice()->SetTexture(0, nullptr);
        RGetDevice()->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        
        struct ColoredVertex {
            float x, y, z, rhw;
            DWORD color;
        };
        
        ColoredVertex vertices[4] = {
            { 100.0f, 100.0f, 0.0f, 1.0f, 0xFFFF0000 }, // Red
            { 300.0f, 100.0f, 0.0f, 1.0f, 0xFF00FF00 }, // Green
            { 300.0f, 300.0f, 0.0f, 1.0f, 0xFF0000FF }, // Blue
            { 100.0f, 300.0f, 0.0f, 1.0f, 0xFFFFFF00 }, // Yellow
        };
        
        RGetDevice()->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, vertices, sizeof(ColoredVertex));
        return;
    }
    
    // Draw textured quad
    static bool logged = false;
    if (!logged) {
        EM_ASM({ console.log('[DebugTextureTest] Drawing textured quad'); });
        logged = true;
    }
    
    // Set up render states for 2D rendering
    auto device = RGetDevice();
    device->SetRenderState(D3DRS_ZENABLE, FALSE);  // Disable depth test for 2D
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);  // No culling
    device->SetRenderState(D3DRS_LIGHTING, FALSE);  // No lighting
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);  // Enable alpha blending
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    
    device->SetTexture(0, g_pDebugTexture->GetTexture());
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
    
    struct TexturedVertex {
        float x, y, z, rhw;
        float u, v;
    };
    
    // Draw a 200x200 quad at (100, 100)
    TexturedVertex vertices[4] = {
        { 100.0f, 100.0f, 0.0f, 1.0f, 0.0f, 0.0f },
        { 300.0f, 100.0f, 0.0f, 1.0f, 1.0f, 0.0f },
        { 300.0f, 300.0f, 0.0f, 1.0f, 1.0f, 1.0f },
        { 100.0f, 300.0f, 0.0f, 1.0f, 0.0f, 1.0f },
    };
    
    // EM_ASM({ console.log('[DebugTextureTest] Calling DrawPrimitiveUP...'); });
    device->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, vertices, sizeof(TexturedVertex));
    // EM_ASM({ console.log('[DebugTextureTest] DrawPrimitiveUP (Textured) completed'); });

    // ALWAYS draw a solid red triangle in the top-right to verify basic rendering
    device->SetTexture(0, nullptr);
    
    struct ColoredVertex {
        float x, y, z, rhw;
        DWORD color;
    };
    
    ColoredVertex triangle[3] = {
        { 600.0f, 50.0f,  0.0f, 1.0f, 0xFFFF0000 }, // Red
        { 750.0f, 50.0f,  0.0f, 1.0f, 0xFFFF0000 },
        { 675.0f, 150.0f, 0.0f, 1.0f, 0xFFFF0000 },
    };
    
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
    device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, triangle, sizeof(ColoredVertex));
    EM_ASM({ console.log('[DebugTextureTest] DrawPrimitiveUP (Solid Red Triangle) completed'); });
}

// Allow toggling the forced solid-draw test from JS/host
extern "C" {
    EMSCRIPTEN_KEEPALIVE void DebugForceCentralSolid(int v) {
        g_force_central_solid = (v != 0);
        EM_ASM({ console.log('[DebugTextureTest] DebugForceCentralSolid set to ' + $0); }, g_force_central_solid);
    }
}

void Cleanup()
{
    if (g_pDebugTexture) {
        RDestroyBaseTexture(g_pDebugTexture);
        g_pDebugTexture = nullptr;
    }
    g_bInitialized = false;
    g_bLoadAttempted = false;
}

} // namespace DebugTextureTest

// External interface
extern "C" {
    EMSCRIPTEN_KEEPALIVE void DebugDrawMRSTexture() {
        DebugTextureTest::Render();
    }
    
    EMSCRIPTEN_KEEPALIVE void DebugCleanupMRSTexture() {
        DebugTextureTest::Cleanup();
    }
}

#endif // DEBUG_TEXTURE_TEST
