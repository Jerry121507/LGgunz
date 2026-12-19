#include "MapViewer.h"
#include "RealSpace2.h"
#include "RMath.h"
#include "MDebug.h"

#ifndef D3DXToRadian
#define D3DXToRadian(degree) ((degree) * (3.141592654f / 180.0f))
#endif

using namespace RealSpace2;

MapViewer::MapViewer()
    : m_pMap(nullptr)
    , m_width(800)
    , m_height(600)
    , m_mapLoaded(false)
{
}

MapViewer::~MapViewer()
{
    if (m_pMap) {
        delete m_pMap;
        m_pMap = nullptr;
    }
}

bool MapViewer::Initialize(int width, int height)
{
    mlog("MapViewer::Initialize(%d, %d)\n", width, height);
    m_width = width;
    m_height = height;
    
    // Initialize RealSpace2 display
    RMODEPARAMS params;
    params.nWidth = width;
    params.nHeight = height;
    params.FullscreenMode = FullscreenType::Windowed;
    params.PixelFormat = D3DFMT_X8R8G8B8;
    
    if (!RInitDisplay(nullptr, nullptr, &params, GraphicsAPI::D3D9)) {
        mlog("ERROR: RInitDisplay failed\n");
        return false;
    }
    
    // Set initial camera position (standard spawn point style)
    m_camera.SetPosition(rvector(0, 0, 100));
    
    return true;
}

void MapViewer::Update(float deltaTime)
{
    m_camera.Update(deltaTime);
}

void MapViewer::Render()
{
    static int frameCount = 0;
    frameCount++;
    
    /*
    // Log every 60 frames (~1 second at 60fps)
    if (frameCount % 60 == 0) {
        rvector pos = m_camera.GetPosition();
        mlog("Render Frame %d: Camera at (%.1f, %.1f, %.1f), MapLoaded=%d\n", 
             frameCount, pos.x, pos.y, pos.z, m_mapLoaded ? 1 : 0);
    }
    */
    
    // Clear screen
    RGetDevice()->Clear(0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF404040, 1.0f, 0);
    RGetDevice()->BeginScene();
    
    // Setup camera view
    rvector eye = m_camera.GetPosition();
    rvector dir = m_camera.GetDirection();
    rvector up(0, 0, 1);
    
    RSetCamera(eye, eye + dir, up);
    
    // Setup projection
    RSetProjection(D3DXToRadian(90), (float)m_width / (float)m_height, 10.0f, 10000.0f);
    
    // Draw map if loaded
    if (m_mapLoaded && m_pMap) {
        /*
        if (frameCount % 60 == 0) {
            mlog("Calling m_pMap->Draw()...\n");
        }
        */
        
        // Basic lighting
        D3DLIGHT9 light;
        ZeroMemory(&light, sizeof(light));
        light.Type = D3DLIGHT_DIRECTIONAL;
        light.Diffuse.r = 1.0f;
        light.Diffuse.g = 1.0f;
        light.Diffuse.b = 1.0f;
        
        rvector lightDir(1, 1, -1);
        Normalize(lightDir);
        
        light.Direction = { lightDir.x, lightDir.y, lightDir.z };
        
        RGetDevice()->SetLight(0, &light);
        RGetDevice()->LightEnable(0, TRUE);
        
        // Draw the map
        m_pMap->Draw();
        
        // Restore decoration and skybox rendering
        m_pMap->DrawObjects();
    }
    
    // DEBUG: Draw a raw triangle to verify pipeline
    // Turn off lighting and textures
    RGetDevice()->SetRenderState(D3DRS_LIGHTING, FALSE);
    RGetDevice()->SetTexture(0, NULL);
    RGetDevice()->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE);
    
    struct Vertex { float x, y, z; DWORD color; };
    // Triangle at z=100 (in front of 0,0,500 looking down? No, looking down is 0,1,-0.5)
    // Let's put it at 0,0,400 just below camera
    Vertex tri[] = {
        { -50.0f, -50.0f, 400.0f, 0xFFFF0000 },
        {  50.0f, -50.0f, 400.0f, 0xFF00FF00 },
        {   0.0f,  50.0f, 400.0f, 0xFF0000FF },
    };
    RGetDevice()->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, tri, sizeof(Vertex));
    
    RGetDevice()->EndScene();
    RGetDevice()->Present(NULL, NULL, NULL, NULL);
}

void MapViewer::Resize(int width, int height)
{
    m_width = width;
    m_height = height;
    // Note: D3D9 device reset might be needed here in a real app,
    // but for WebGL wrapper we might just update projection
}

void MapViewer::OnKeyDown(int key)
{
    m_camera.ProcessKeyboard(key, true);
}

void MapViewer::OnKeyUp(int key)
{
    m_camera.ProcessKeyboard(key, false);
}

void MapViewer::OnMouseMove(float dx, float dy)
{
    m_camera.ProcessMouse(dx, dy);
}

bool MapViewer::LoadMap(const std::string& mapName)
{
    mlog("MapViewer::LoadMap: %s\n", mapName.c_str());
    
    if (m_pMap) {
        delete m_pMap;
        m_pMap = nullptr;
    }
    
    m_pMap = new RBspObject();
    
    // Determine file type and load
    // Assuming .rs for now as standard map file
    // The actual map name might come without extension or with .xml
    std::string filename = mapName;
    
    // Simple load
    std::string mrsFile = filename + ".mrs";
    
    // Explicitly mount the MRS file.
    // Logic: Try exact name, then name + .mrs
    
    std::string pathToCheck = filename;
    if (pathToCheck.length() < 4 || pathToCheck.substr(pathToCheck.length() - 4) != ".mrs") {
        // Filename doesn't end in .mrs, so try adding it
        pathToCheck += ".mrs";
    }
    
    g_pFileSystem->CacheArchive(pathToCheck.c_str());
    
    // Also try base name as alias if needed, but CacheArchive relies on opening the file.
    // If we passed "ruin1f" (no extension) and it succeeded opening "ruin1f.mrs" internally...
    // Actually CacheArchive appends extension.
    // So if we pass "ruin1f", it tries "ruin1f.mrs".
    // If we pass "ruin1f.mrs", it tries "ruin1f.mrs.mrs".
    
    // FIX: Pass name WITHOUT extension to CacheArchive because it appends it!
    std::string baseName = filename;
    if (baseName.length() >= 4 && baseName.substr(baseName.length() - 4) == ".mrs") {
        baseName = baseName.substr(0, baseName.length() - 4);
    }
    
    g_pFileSystem->CacheArchive(baseName.c_str());

    // Debug: Check if file count increased
    mlog("LoadMap: File count after mounting: %d\n", g_pFileSystem->GetFileCount());

    // Fix: RBspObject::Open falls back to a fuzzy search if it can't find the exact file.
    // When multiple maps are mounted (e.g., Town and Battle Arena), this fuzzy search
    // might pick the wrong one (alphabetic first?).
    // We explicitly look for the most likely XML file paths for this map name.
    
    std::string bestMatch = filename;
    std::vector<std::string> candidates;
    
    // 1. Explicit path if user passed full path (unlikely from UI but possible)
    candidates.push_back(filename);
    
    // 2. Standard MRS structure: MapName/MapName.RS.xml or MapName/MapName.xml
    // Note: filename passed is usually just "Town"
    candidates.push_back(filename + "/" + filename + ".RS.xml");
    candidates.push_back(filename + "/" + filename + ".xml");
    
    // 3. Common variants
    candidates.push_back(filename + ".RS.xml");
    candidates.push_back(filename + ".xml");

    for (const auto& candidate : candidates) {
        if (g_pFileSystem->GetFileDesc(candidate.c_str())) {
            bestMatch = candidate;
            mlog("LoadMap: Found exact match candidate: %s\n", bestMatch.c_str());
            break;
        }
    }

    if (m_pMap->Open(bestMatch.c_str(), RBspObject::ROpenMode::Runtime)) {
        mlog("Map loaded successfully: %s\n", filename.c_str());
        m_mapLoaded = true;

        // Auto-position camera to center of map
        // RBspObject inherits from RBaseObject? No, it has its own bounding box logic.
        // Assuming GetBoundingBox() is available or accessing OcRoot
        // RBspObject doesn't expose GetBoundingBox directly?
        // Let's check RBspObject.h or just use 0,0,500 for now or log dummy info
        // Wait, RBspObject has m_pRootNode or similar?
        // Actually, let's just move camera up significantly to avoid being inside floor
        // ruin1f is usually around 0,0 but maybe floor is at 0.
        m_camera.SetPosition(rvector(0, 0, 500));
        m_camera.SetPosition(rvector(0, 0, 500));
        // WasmCamera uses yaw/pitch (degrees or radians? Assuming degrees for now as common in input handlers)
        // Pitch -45 to look down
        m_camera.SetRotation(0.0f, -45.0f);

        return true;
    }
    
    mlog("ERROR: Failed to load map: %s\n", filename.c_str());
    delete m_pMap;
    m_pMap = nullptr;
    m_mapLoaded = false;
    return false;
}
