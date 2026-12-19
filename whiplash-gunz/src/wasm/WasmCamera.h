#pragma once

#include "RTypes.h"
#include "MUtil.h"

class WasmCamera {
public:
    WasmCamera();
    
    void Update(float deltaTime);
    void SetPosition(const rvector& pos);
    void SetRotation(float yaw, float pitch);
    void ProcessKeyboard(int key, bool pressed);
    void ProcessMouse(float dx, float dy);
    
    rvector GetPosition() const { return m_position; }
    rvector GetDirection() const;
    rmatrix GetViewMatrix() const;
    
private:
    rvector m_position;
    float m_yaw;
    float m_pitch;
    float m_moveSpeed;
    float m_mouseSensitivity;
    bool m_keys[256];
};
