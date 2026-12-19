#pragma once

#include "WasmCamera.h"
#include "d3d9.h"
#include "RBspObject.h"
#include <string>

using namespace RealSpace2;

class MapViewer {
public:
    MapViewer();
    ~MapViewer();
    
    // Lifecycle
    bool Initialize(int width, int height);
    void Update(float deltaTime);
    void Render();
    void Resize(int width, int height);
    
    // Input
    void OnKeyDown(int key);
    void OnKeyUp(int key);
    void OnMouseMove(float dx, float dy);
    
    // Map loading
    bool LoadMap(const std::string& mapName);
    
private:
    WasmCamera m_camera;
    RBspObject* m_pMap;
    int m_width;
    int m_height;
    bool m_mapLoaded;
};
