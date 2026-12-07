#pragma once

#include "Camera/Camera.h"

/// カメラの操作だけを担当する。CameraManager が所有し、Game が更新順序を決める。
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
