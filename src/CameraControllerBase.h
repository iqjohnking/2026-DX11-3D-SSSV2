#pragma once

#include "Camera.h"

// 相機の操作だけを担当する。所有権と更新順序は場面と Game が管理する。
class CameraControllerBase
{
public:
    virtual ~CameraControllerBase() = default;
    CameraControllerBase(const CameraControllerBase&) = delete;
    CameraControllerBase& operator=(const CameraControllerBase&) = delete;

    virtual void ResetFromCamera(const Camera& camera) = 0;
    virtual void Update(Camera& camera, float deltaTime) = 0;

protected:
    CameraControllerBase() = default;
};
