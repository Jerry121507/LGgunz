#include <cstdio>
#include <cstring>
#include "RealSpace2.h"
#include "d3d9.h"

using namespace RealSpace2;

int main()
{
    printf("Starting RInitDisplay Test...\n");

    // Define params
    RMODEPARAMS params;
    memset(&params, 0, sizeof(params));
    params.nWidth = 800;
    params.nHeight = 600;
    params.FullscreenMode = FullscreenType::Windowed;
    params.PixelFormat = (RPIXELFORMAT)D3DFMT_A8R8G8B8; // Cast u32 if needed
    
    HWND hWnd = (HWND)1; // Dummy handle
    HINSTANCE inst = (HINSTANCE)1; // Dummy instance

    printf("Calling RInitDisplay...\n");
    bool result = RInitDisplay(hWnd, inst, &params, GraphicsAPI::D3D9);

    if (result)
    {
        printf("RInitDisplay SUCCESS!\n");
        // RCloseDisplay(); // Optional cleanup, might crash if d3d9 cleanup is partial
    }
    else
    {
        printf("RInitDisplay FAILED!\n");
    }

    return 0;
}
