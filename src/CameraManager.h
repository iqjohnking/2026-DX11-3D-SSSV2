#pragma once

#include <memory>

class Camera;

// SceneManager の現在の場面から相機と制御を取得する。借用指標を別途保存しない。
class CameraManager final
{
public:
    static std::shared_ptr<CameraManager> GetInstance();
    CameraManager(const CameraManager&) = delete;
    CameraManager& operator=(const CameraManager&) = delete;

    // 場面がない場合は nullptr。返す相機は場面が所有し、切り替え後は再取得する。
    Camera* GetCurrentCamera() const;
    // Game が物件と衝突の更新後に一度呼ぶ。
    void Update(float deltaTime);

private:
    CameraManager() = default;
};
