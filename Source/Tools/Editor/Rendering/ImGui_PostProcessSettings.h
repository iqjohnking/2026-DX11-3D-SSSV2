#pragma once

class PostProcessPipeline;

/// Debug 専用。各パスの設定を編集するだけで、描画やファイル保存は行わない。
namespace ImGui_PostProcessSettings
{
    bool Draw(PostProcessPipeline& postProcess);
}
