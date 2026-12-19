#!/bin/bash
set -e

echo "Building D3D9 Wrapper PoC..."

# Create build directory
mkdir -p build
cd build

# Configure with Emscripten
emcmake cmake ..

# Build
emmake make

echo ""
echo "Build complete!"
echo "Output files:"
echo "  - build/d3d9-poc.html"
echo "  - build/d3d9-poc.js"
echo "  - build/d3d9-poc.wasm"
echo ""
echo "To test, run a local server:"
echo "  cd build && python3 -m http.server 8000"
echo "Then open: http://localhost:8000/d3d9-poc.html"
