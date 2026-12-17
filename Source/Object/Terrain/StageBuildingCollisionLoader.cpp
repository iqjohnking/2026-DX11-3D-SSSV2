#include "Object/Terrain/StageBuildingCollisionLoader.h"

#include <utility>

#include "File/JsonData.h"

namespace
{
    constexpr float kRadiansPerDegree = 3.14159265358979f / 180.0f;

    StageBuildingCollisionShape ReadBox(const nlohmann::json& item, const std::string& context)
    {
        JsonData::CheckKeys(item, {"type", "min", "max", "yawDegrees"}, false, context);
        if (!item.contains("min") || !item.contains("max"))
        {
            JsonData::Fail(context, "a box requires min and max.");
        }
        StageBuildingCollisionShape shape;
        JsonData::Read(item, "min", shape.Bounds.Min, context);
        JsonData::Read(item, "max", shape.Bounds.Max, context);
        if (shape.Bounds.Min.x >= shape.Bounds.Max.x || shape.Bounds.Min.y >= shape.Bounds.Max.y ||
            shape.Bounds.Min.z >= shape.Bounds.Max.z)
        {
            JsonData::Fail(context, "min must be smaller than max on every axis.");
        }
        float yawDegrees = 0.0f;
        JsonData::Read(item, "yawDegrees", yawDegrees, context);
        shape.Yaw = yawDegrees * kRadiansPerDegree;
        return shape;
    }

    StageBuildingCollisionShape ReadFrustum(const nlohmann::json& item, const std::string& context)
    {
        JsonData::CheckKeys(item,
            {"type", "position", "yawDegrees", "width", "depth", "height", "topWidth", "topDepth"}, true, context);
        StageBuildingCollisionShape shape;
        shape.Type = StageBuildingCollisionShape::Kind::Frustum;
        float yawDegrees = 0.0f;
        JsonData::Read(item, "position", shape.Position, context);
        JsonData::Read(item, "yawDegrees", yawDegrees, context);
        shape.Yaw = DirectX::XMConvertToRadians(yawDegrees);
        JsonData::ReadPositive(item, "width", shape.Width, context);
        JsonData::ReadPositive(item, "depth", shape.BottomLength, context);
        JsonData::ReadPositive(item, "height", shape.Height, context);
        JsonData::ReadNonNegative(item, "topWidth", shape.TopWidth, context);
        JsonData::ReadNonNegative(item, "topDepth", shape.TopLength, context);
        if (shape.TopWidth > shape.Width || shape.TopLength > shape.BottomLength)
        {
            JsonData::Fail(context, "topWidth and topDepth must not exceed width and depth.");
        }
        return shape;
    }

    StageBuildingCollisionShape ReadRamp(const nlohmann::json& item, const std::string& context)
    {
        JsonData::CheckKeys(item,
            {"type", "position", "yawDegrees", "width", "height", "bottomLength", "topLength", "topPosition"}, true, context);
        StageBuildingCollisionShape shape;
        shape.Type = StageBuildingCollisionShape::Kind::Ramp;
        float yawDegrees = 0.0f;
        JsonData::Read(item, "position", shape.Position, context);
        JsonData::Read(item, "yawDegrees", yawDegrees, context);
        JsonData::ReadPositive(item, "width", shape.Width, context);
        JsonData::ReadPositive(item, "height", shape.Height, context);
        JsonData::ReadPositive(item, "bottomLength", shape.BottomLength, context);
        JsonData::ReadPositive(item, "topLength", shape.TopLength, context);
        JsonData::Read(item, "topPosition", shape.TopPosition, context);
        if (shape.TopLength > shape.BottomLength)
        {
            JsonData::Fail(context + ".topLength", "must not exceed bottomLength.");
        }
        if (shape.TopPosition < 0.0f || shape.TopPosition > 1.0f)
        {
            JsonData::Fail(context + ".topPosition", "must be 0 to 1.");
        }
        shape.Yaw = yawDegrees * kRadiansPerDegree;
        return shape;
    }
}

bool StageBuildingCollisionLoader::Load(int modelIndex, std::vector<StageBuildingCollisionShape>& outShapes, std::string& error)
{
    const std::string path = "assets/settings/building_colliders.json";
    try
    {
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::CheckKeys(document, {"formatVersion", "buildings"}, true, path);
        JsonData::RequireFormatVersion(document, 1, path);
        const nlohmann::json& buildings = JsonData::Object(document, "buildings", path);

        const std::string number = (modelIndex < 10) ? "0" + std::to_string(modelIndex) : std::to_string(modelIndex);
        const std::string key = "building_" + number;
        const std::string listPath = path + ".buildings." + key;
        if (!buildings.contains(key) || !buildings.at(key).is_array() || buildings.at(key).empty())
        {
            JsonData::Fail(listPath, "must be a non-empty array of shapes.");
        }
        std::vector<StageBuildingCollisionShape> shapes;
        const nlohmann::json& list = buildings.at(key);
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            // 番号はデバッグ表示の「建物番号-何個目」と同じく 1 から数える。
            const std::string itemPath = listPath + "[" + std::to_string(i + 1) + "]";
            JsonData::RequireObject(list[i], itemPath);
            std::string type = "box";
            JsonData::Read(list[i], "type", type, itemPath);
            if (type == "box")
            {
                shapes.push_back(ReadBox(list[i], itemPath));
            }
            else if (type == "ramp")
            {
                shapes.push_back(ReadRamp(list[i], itemPath));
            }
            else if (type == "frustum")
            {
                shapes.push_back(ReadFrustum(list[i], itemPath));
            }
            else
            {
                JsonData::Fail(itemPath + ".type", "must be box, ramp or frustum.");
            }
        }
        outShapes = std::move(shapes);
        error.clear();
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}
