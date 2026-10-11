#include "DebugUI_TestModelObj.h"

#include "DebugUI_ModelAppearance.h"
#include "TestModelObj.h"

void DebugUI_TestModelObj::Draw(TestModelObj& object)
{
    DebugUI_ModelAppearance::Draw(object.GetModelAppearance());
}
