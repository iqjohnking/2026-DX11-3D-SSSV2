#pragma once

class ObjectBase;

// 描画中だけ物件を借用し、共通の編集項目を表示する。
namespace DebugUI_ObjectBase
{
    void Draw(ObjectBase& object);
}
