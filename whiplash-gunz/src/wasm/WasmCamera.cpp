#include "WasmCamera.h"
#include "RMath.h"
#include <cmath>
#include <cstring>

using namespace RealSpace2;

WasmCamera::WasmCamera()
    : m_position(0, 0, 0)
    , m_yaw(0.0f)
    , m_pitch(0.0f)
    , m_moveSpeed(500.0f)
    , m_mouseSensitivity(0.1f)
{
    memset(m_keys, 0, sizeof(m_keys));
}

void WasmCamera::Update(float deltaTime)
{
    rvector forward = GetDirection();
    rvector right = CrossProduct(forward, rvector(0, 0, 1));
    Normalize(right);
    
    rvector movement(0, 0, 0);
    
    // WASD movement
    if (m_keys['W'] || m_keys['w']) movement = movement + forward;
    if (m_keys['S'] || m_keys['s']) movement = movement - forward;
    if (m_keys['A'] || m_keys['a']) movement = movement - right;
    if (m_keys['D'] || m_keys['d']) movement = movement + right;
    
    // Vertical movement
    if (m_keys[' ']) movement.z += 1.0f;  // Space - up
    if (m_keys['C'] || m_keys['c']) movement.z -= 1.0f;  // C - down
    
    if (Magnitude(movement) > 0.0f) {
        Normalize(movement);
        m_position = m_position + (movement * m_moveSpeed * deltaTime);
    }
}

void WasmCamera::SetPosition(const rvector& pos)
{
    m_position = pos;
}

void WasmCamera::SetRotation(float yaw, float pitch)
{
    m_yaw = yaw;
    m_pitch = pitch;
    
    // Clamp pitch to avoid gimbal lock
    const float maxPitch = 89.0f * (3.14159f / 180.0f);
    if (m_pitch > maxPitch) m_pitch = maxPitch;
    if (m_pitch < -maxPitch) m_pitch = -maxPitch;
}

void WasmCamera::ProcessKeyboard(int key, bool pressed)
{
    if (key >= 0 && key < 256) {
        m_keys[key] = pressed;
    }
}

void WasmCamera::ProcessMouse(float dx, float dy)
{
    m_yaw += dx * m_mouseSensitivity * (3.14159f / 180.0f);
    m_pitch += dy * m_mouseSensitivity * (3.14159f / 180.0f);
    
    // Clamp pitch
    const float maxPitch = 89.0f * (3.14159f / 180.0f);
    if (m_pitch > maxPitch) m_pitch = maxPitch;
    if (m_pitch < -maxPitch) m_pitch = -maxPitch;
}

rvector WasmCamera::GetDirection() const
{
    rvector dir;
    dir.x = cos(m_pitch) * cos(m_yaw);
    dir.y = cos(m_pitch) * sin(m_yaw);
    dir.z = sin(m_pitch);
    Normalize(dir);
    return dir;
}

rmatrix WasmCamera::GetViewMatrix() const
{
    rvector forward = GetDirection();
    rvector target = m_position + forward;
    rvector up(0, 0, 1);
    
    return ViewMatrix(m_position, target, up);
}
