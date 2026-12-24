/// @file
/// @brief 真上から見た地形を、歩ける床・壁・砂地の印に塗り分ける。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
struct PixelInput
{
    float4 Position : SV_POSITION;
    // R は範囲内の高さなら歩ける、G は範囲より高ければ壁、B は砂地。
    float4 Marks : COLOR;
    // x はワールドの高さ。
    float2 Height : TEXCOORD0;
    // 歩ける床の高さの下限と上限。
    float2 FloorRange : TEXCOORD1;
};

float4 main(PixelInput input) : SV_TARGET
{
    float height = input.Height.x;
    float isAboveMin = step(input.FloorRange.x, height);
    float isBelowMax = step(height, input.FloorRange.y);
    return float4(input.Marks.r * isAboveMin * isBelowMax, input.Marks.g * (1.0f - isBelowMax), input.Marks.b, 1.0f);
}

/// @endcond
