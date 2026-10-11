struct NormalDebugPixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR0;
};

// 光源と材質色を適用せず、線の根元から先端までの色を表示する。
float4 main(NormalDebugPixelInput input) : SV_Target
{
    return input.Color;
}
