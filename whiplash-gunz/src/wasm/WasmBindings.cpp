#include "MapViewer.h"
#include "WasmFileUtils.h"
#include "MDebug.h"
#include <emscripten.h>
#include <string>
#include "MZFileSystem.h"

// Global instance
static MapViewer* g_pViewer = nullptr;

namespace RealSpace2 {
    extern MZFileSystem* g_pFileSystem;
}

extern "C" {

EMSCRIPTEN_KEEPALIVE
int init_viewer(int width, int height) {
    if (g_pViewer) delete g_pViewer;
    g_pViewer = new MapViewer();
    return g_pViewer->Initialize(width, height) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void update_viewer(float deltaTime) {
    if (g_pViewer) g_pViewer->Update(deltaTime);
}

EMSCRIPTEN_KEEPALIVE
void render_viewer() {
    if (g_pViewer) g_pViewer->Render();
}

EMSCRIPTEN_KEEPALIVE
void resize_viewer(int width, int height) {
    if (g_pViewer) g_pViewer->Resize(width, height);
}

EMSCRIPTEN_KEEPALIVE
void on_key_down(int key) {
    if (g_pViewer) g_pViewer->OnKeyDown(key);
}

EMSCRIPTEN_KEEPALIVE
void on_key_up(int key) {
    if (g_pViewer) g_pViewer->OnKeyUp(key);
}

EMSCRIPTEN_KEEPALIVE
void on_mouse_move(float dx, float dy) {
    if (g_pViewer) g_pViewer->OnMouseMove(dx, dy);
}

EMSCRIPTEN_KEEPALIVE
int load_map(const char* filename) {
    if (g_pViewer && filename) {
        return g_pViewer->LoadMap(filename) ? 1 : 0;
    }
    return 0;
}

EMSCRIPTEN_KEEPALIVE
int mount_archive(const char* filename) {
    if (RealSpace2::g_pFileSystem && filename) {
        mlog("Mounting archive manually: %s\n", filename);
        RealSpace2::g_pFileSystem->CacheArchive(filename);
        return 1;
    }
    return 0;
}

}
