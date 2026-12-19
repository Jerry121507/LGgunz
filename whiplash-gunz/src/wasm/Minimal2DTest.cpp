// Minimal 2D rendering test for D3D9->WebGL wrapper validation
// Phase 1: Colored triangle using XYZRHW (pre-transformed screen space)
// Phase 2: Textured quad with manually created RGBA texture
// Phase 3: Load and render real texture from PNG/JPG file

#include <emscripten/emscripten.h>
#include <emscripten/html5.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "wasm-d3d9-wrapper/d3d9.h"

// Don't define STB_IMAGE_IMPLEMENTATION here - it's already in d3d9.cpp
#include "wasm-d3d9-wrapper/stb_image.h"

static IDirect3DDevice9* g_pDevice = nullptr;
static IDirect3DTexture9* g_pTestTexture = nullptr;
static IDirect3DTexture9* g_pMRSTexture = nullptr;  // Phase 3: texture from file
static int g_testPhase = 1;  // 1=colored triangle, 2=textured quad, 3=File texture, 4=2D+3D

struct ColoredVertex2D {
    float x, y, z, rhw;  // Pre-transformed screen coordinates
    DWORD color;         // D3DCOLOR_ARGB format
};

struct TexturedVertex2D {
    float x, y, z, rhw;  // Pre-transformed screen coordinates
    DWORD color;         // D3DCOLOR_ARGB format (for vertex color modulation)
    float u, v;          // Texture coordinates
};

#define D3DFVF_COLOREDVERTEX2D (D3DFVF_XYZRHW | D3DFVF_DIFFUSE)
#define D3DFVF_TEXTUREDVERTEX2D (D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1)

struct Vertex3D {
    float x, y, z;
    DWORD color;
};
#define D3DFVF_VERTEX3D (D3DFVF_XYZ | D3DFVF_DIFFUSE)

bool CreateTestTexture() {
    printf("[Phase 2] Creating 4x4 test texture...\n");
    
    // Create a 4x4 texture with checkerboard pattern
    HRESULT hr = g_pDevice->CreateTexture(4, 4, 1, 0, D3DFMT_A8R8G8B8, 
                                          D3DPOOL_MANAGED, &g_pTestTexture, nullptr);
    if (FAILED(hr)) {
        printf("[ERROR] CreateTexture failed: 0x%08lX\n", hr);
        return false;
    }
    
    // Lock the texture and fill with data
    D3DLOCKED_RECT lockedRect;
    hr = g_pTestTexture->LockRect(0, &lockedRect, nullptr, 0);
    if (FAILED(hr)) {
        printf("[ERROR] LockRect failed: 0x%08lX\n", hr);
        return false;
    }
    
    // Fill with checkerboard pattern (magenta and cyan)
    DWORD* pixels = (DWORD*)lockedRect.pBits;
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            bool isEven = ((x + y) % 2) == 0;
            // ARGB format: full alpha, alternating colors
            pixels[y * 4 + x] = isEven ? 
                D3DCOLOR_ARGB(255, 255, 0, 255) :  // Magenta
                D3DCOLOR_ARGB(255, 0, 255, 255);   // Cyan
        }
    }
    
    hr = g_pTestTexture->UnlockRect(0);
    if (FAILED(hr)) {
        printf("[ERROR] UnlockRect failed: 0x%08lX\n", hr);
        return false;
    }
    
    printf("[Phase 2] ✅ Test texture created successfully\n");
    printf("[Phase 2] Pattern: 4x4 magenta/cyan checkerboard\n");
    return true;
}

bool LoadTextureFromFile(const char* filename, IDirect3DTexture9** ppTexture) {
    printf("[Phase 3] Loading texture from file: %s\n", filename);
    
    FILE* fp = fopen(filename, "rb");
    if (!fp) {
        printf("[ERROR] Failed to open file: %s\n", filename);
        return false;
    }
    
    fseek(fp, 0, SEEK_END);
    size_t fileSize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    printf("[Phase 3] File size: %zu bytes\n", fileSize);
    
    unsigned char* fileData = (unsigned char*)malloc(fileSize);
    if (fread(fileData, 1, fileSize, fp) != fileSize) {
        printf("[ERROR] Failed to read file data\n");
        free(fileData);
        fclose(fp);
        return false;
    }
    fclose(fp);
    
    // Decode image using stb_image
    int width, height, channels;
    unsigned char* imageData = stbi_load_from_memory(
        fileData, 
        fileSize, 
        &width, &height, &channels, 
        4  // Force RGBA
    );
    free(fileData);
    
    if (!imageData) {
        printf("[ERROR] stbi_load failed: %s\n", stbi_failure_reason());
        return false;
    }
    
    printf("[Phase 3] Image decoded: %dx%d, %d channels\n", width, height, channels);
    
    // Create D3D texture
    HRESULT hr = g_pDevice->CreateTexture(
        width, height, 1, 0, 
        D3DFMT_A8R8G8B8, 
        D3DPOOL_MANAGED, 
        ppTexture, 
        nullptr
    );
    
    if (FAILED(hr)) {
        printf("[ERROR] CreateTexture failed: 0x%08lX\n", hr);
        stbi_image_free(imageData);
        return false;
    }
    
    // Lock and copy pixel data
    D3DLOCKED_RECT lockedRect;
    hr = (*ppTexture)->LockRect(0, &lockedRect, nullptr, 0);
    if (FAILED(hr)) {
        printf("[ERROR] LockRect failed: 0x%08lX\n", hr);
        stbi_image_free(imageData);
        (*ppTexture)->Release();
        *ppTexture = nullptr;
        return false;
    }
    
    // Copy RGBA data (stb_image outputs RGBA, D3D expects BGRA in memory for A8R8G8B8)
    // The wrapper should handle BGRA->RGBA conversion in UnlockRect
    DWORD* destPixels = (DWORD*)lockedRect.pBits;
    unsigned char* srcPixels = imageData;
    
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            int idx = (y * width + x) * 4;
            unsigned char r = srcPixels[idx + 0];
            unsigned char g = srcPixels[idx + 1];
            unsigned char b = srcPixels[idx + 2];
            unsigned char a = srcPixels[idx + 3];
            
            // Store in BGRA order (native D3DFMT_A8R8G8B8 format)
            destPixels[y * (lockedRect.Pitch / 4) + x] = 
                (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    
    hr = (*ppTexture)->UnlockRect(0);
    stbi_image_free(imageData);
    
    if (FAILED(hr)) {
        printf("[ERROR] UnlockRect failed: 0x%08lX\n", hr);
        (*ppTexture)->Release();
        *ppTexture = nullptr;
        return false;
    }
    
    printf("[Phase 3] ✅ Texture loaded successfully: %s (%dx%d)\n", filename, width, height);
    return true;
}

void RenderPhase1() {
    // RGB gradient triangle in screen space
    ColoredVertex2D vertices[3] = {
        // Top vertex (red)
        { 400.0f,  50.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 255, 0, 0) },
        // Bottom-left (green)
        { 200.0f, 400.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 0, 255, 0) },
        // Bottom-right (blue)
        { 600.0f, 400.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 0, 0, 255) }
    };

    g_pDevice->SetFVF(D3DFVF_COLOREDVERTEX2D);
    g_pDevice->SetTexture(0, nullptr);  // Disable texture
    g_pDevice->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, vertices, sizeof(ColoredVertex2D));
}

void RenderPhase2() {
    if (!g_pTestTexture) return;
    
    // Textured quad with checkerboard pattern
    // Draw large enough to see the 4x4 texture clearly
    TexturedVertex2D vertices[4] = {
        // Top-left
        { 250.0f, 150.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 0.0f, 0.0f },
        // Top-right
        { 550.0f, 150.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 1.0f, 0.0f },
        // Bottom-left
        { 250.0f, 450.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 0.0f, 1.0f },
        // Bottom-right
        { 550.0f, 450.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 1.0f, 1.0f }
    };
    
    g_pDevice->SetFVF(D3DFVF_TEXTUREDVERTEX2D);
    g_pDevice->SetTexture(0, g_pTestTexture);
    
    // Draw two triangles to form a quad
    g_pDevice->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices, sizeof(TexturedVertex2D));
}

void RenderPhase3() {
    if (!g_pMRSTexture) return;
    
    // Render file texture as centered quad
    TexturedVertex2D vertices[4] = {
        // Top-left
        { 100.0f,  50.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 0.0f, 0.0f },
        // Top-right
        { 700.0f,  50.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 1.0f, 0.0f },
        // Bottom-left
        { 100.0f, 550.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 0.0f, 1.0f },
        // Bottom-right
        { 700.0f, 550.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 1.0f, 1.0f }
    };
    
    g_pDevice->SetFVF(D3DFVF_TEXTUREDVERTEX2D);
    g_pDevice->SetTexture(0, g_pMRSTexture);
    
    g_pDevice->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices, sizeof(TexturedVertex2D));
}

void RenderPhase4() {
    // 1. 3D Pass: Rotating Triangle
    static float angle = 0.0f;
    angle += 0.05f;

    // Set matrices
    D3DMATRIX matWorld, matView, matProj;
    
    // World: Rotation
    memset(&matWorld, 0, sizeof(matWorld));
    matWorld.m[0][0] = cosf(angle);
    matWorld.m[0][2] = -sinf(angle);
    matWorld.m[1][1] = 1.0f;
    matWorld.m[2][0] = sinf(angle);
    matWorld.m[2][2] = cosf(angle);
    matWorld.m[3][3] = 1.0f;
    g_pDevice->SetTransform(D3DTS_WORLD, &matWorld);

    // View: Identity (Cam at 0,0,0 looking at 0,0,1)
    memset(&matView, 0, sizeof(matView));
    matView.m[0][0] = 1.0f;
    matView.m[1][1] = 1.0f;
    matView.m[2][2] = 1.0f;
    matView.m[3][2] = 5.0f; // Look from 5 units away
    matView.m[3][3] = 1.0f;
    g_pDevice->SetTransform(D3DTS_VIEW, &matView);

    // Projection: Simple perspective
    memset(&matProj, 0, sizeof(matProj));
    float aspect = 800.0f / 600.0f;
    float fov = 3.14159f / 4.0f;
    float h = 1.0f / tanf(fov * 0.5f);
    float w = h / aspect;
    matProj.m[0][0] = w;
    matProj.m[1][1] = h;
    matProj.m[2][2] = 1000.0f / (1000.0f - 0.1f);
    matProj.m[2][3] = 1.0f;
    matProj.m[3][2] = -(1000.0f * 0.1f) / (1000.0f - 0.1f);
    g_pDevice->SetTransform(D3DTS_PROJECTION, &matProj);

    // Render 3D Triangle
    Vertex3D tri[3] = {
        {  0.0f,  1.0f, 0.0f, D3DCOLOR_ARGB(255, 255, 0, 0) },
        {  1.0f, -1.0f, 0.0f, D3DCOLOR_ARGB(255, 0, 255, 0) },
        { -1.0f, -1.0f, 0.0f, D3DCOLOR_ARGB(255, 0, 0, 255) }
    };

    g_pDevice->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    g_pDevice->SetFVF(D3DFVF_VERTEX3D);
    g_pDevice->SetTexture(0, nullptr);
    g_pDevice->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, tri, sizeof(Vertex3D));

    // 2. 2D Pass: Static UI Quad (Overlay)
    // Reuse Phase 2 quad logic but smaller and in the corner
    TexturedVertex2D uiQuad[4] = {
        { 10.0f,  10.0f, 0.0f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 0.0f, 0.0f },
        { 210.0f, 10.0f, 0.0f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 1.0f, 0.0f },
        { 10.0f, 210.0f, 0.0f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 0.0f, 1.0f },
        { 210.0f, 210.0f, 0.0f, 1.0f, D3DCOLOR_ARGB(255, 255, 255, 255), 1.0f, 1.0f }
    };

    g_pDevice->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    g_pDevice->SetFVF(D3DFVF_TEXTUREDVERTEX2D);
    g_pDevice->SetTexture(0, g_pTestTexture ? g_pTestTexture : g_pMRSTexture);
    g_pDevice->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, uiQuad, sizeof(TexturedVertex2D));
}

void RenderFrame() {
    if (!g_pDevice) return;

    // Clear to dark blue
    g_pDevice->Clear(0, nullptr, D3DCLEAR_TARGET, 
                     D3DCOLOR_ARGB(255, 20, 20, 60), 1.0f, 0);
    
    g_pDevice->BeginScene();

    if (g_testPhase == 1) {
        RenderPhase1();
    } else if (g_testPhase == 2) {
        RenderPhase2();
    } else if (g_testPhase == 3) {
        RenderPhase3();
    } else if (g_testPhase == 4) {
        RenderPhase4();
    }

    g_pDevice->EndScene();
    g_pDevice->Present(nullptr, nullptr, nullptr, nullptr);
}

void MainLoop() {
    RenderFrame();
}

int main(int argc, char* argv[]) {
    // Check for phase parameter
    if (argc > 1) {
        g_testPhase = atoi(argv[1]);
        if (g_testPhase < 1 || g_testPhase > 4) {
            printf("[WARNING] Invalid phase %d, defaulting to 1\n", g_testPhase);
            g_testPhase = 1;
        }
    }
    
    printf("[Minimal2DTest] Starting Phase %d\n", g_testPhase);
    if (g_testPhase == 1) {
        printf("[Phase 1] Colored triangle test - validates vertex pipeline\n");
    } else if (g_testPhase == 3) {
        printf("[Phase 3] File texture test - validates file loading and image decoding\n");
    } else {
        printf("[Phase 4] 2D+3D Hybrid test - validates that 3D camera does not affect 2D UI\n");
    }

    // Initialize D3D9 device
    IDirect3D9* pD3D = Direct3DCreate9(D3D_SDK_VERSION);
    if (!pD3D) {
        printf("[ERROR] Failed to create D3D9 interface\n");
        return 1;
    }

    D3DPRESENT_PARAMETERS pp = {};
    pp.BackBufferWidth = 800;
    pp.BackBufferHeight = 600;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.Windowed = TRUE;

    HRESULT hr = pD3D->CreateDevice(
        D3DADAPTER_DEFAULT,
        D3DDEVTYPE_HAL,
        nullptr,
        D3DCREATE_HARDWARE_VERTEXPROCESSING,
        &pp,
        &g_pDevice
    );

    if (FAILED(hr) || !g_pDevice) {
        printf("[ERROR] Failed to create D3D9 device: 0x%08lX\n", hr);
        return 1;
    }

    printf("[Minimal2DTest] ✅ Device created successfully\n");

    // Set default render states
    g_pDevice->SetRenderState(D3DRS_LIGHTING, FALSE);
    g_pDevice->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    g_pDevice->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);

    // Enable alpha blending
    g_pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    g_pDevice->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    g_pDevice->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);

    // Phase 2 or 4: Create/Check test texture
    if (g_testPhase == 2 || g_testPhase == 4) {
        if (!CreateTestTexture()) {
            printf("[ERROR] Failed to create test texture\n");
        } else {
            g_pDevice->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
            g_pDevice->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
            g_pDevice->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        }
    }

    // Phase 3: Load real image from file
    if (g_testPhase == 3) {
        // Try common GunZ asset locations
        if (!LoadTextureFromFile("Interface/loadable/loginbg.jpg", &g_pMRSTexture)) {
             if (!LoadTextureFromFile("loginbg.jpg", &g_pMRSTexture)) {
                 printf("[ERROR] Failed to load Phase 3 texture, falling back to Phase 2\n");
                 g_testPhase = 2;
                 CreateTestTexture();
             }
        }
    }

    printf("\n=== Expected Output ===\n");
    if (g_testPhase == 1) {
        printf("Phase 1: RGB gradient triangle (red/green/blue vertices)\n");
    } else if (g_testPhase == 2) {
        printf("Phase 2: 4x4 checkerboard quad (magenta/cyan squares)\n");
        printf("  ✅ If checkerboard visible → Texture pipeline working\n");
        printf("  ❌ If solid color → Check texture upload or sampling\n");
    } else if (g_testPhase == 3) {
        printf("Phase 3: Real image loaded from file system\n");
        printf("  ✅ If image visible → File loading + Image decoding + Texture pipeline working\n");
        printf("  ❌ If not visible → Check file path or image format\n");
    } else {
        printf("Phase 4: Rotating 3D triangle + Static 2D quad overlay\n");
        printf("  ✅ If 2D quad is static while 3D spins → Pipeline independence confirmed\n");
    }
    printf("=======================\n\n");

    // Start render loop
    emscripten_set_main_loop(MainLoop, 0, 1);

    return 0;
}
