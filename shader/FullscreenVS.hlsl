/// @file
/// @brief 頂点バッファを使わず、全画面を覆う三角形を一枚作る。
/// @par エントリーポイント
/// `main`（頂点シェーダー）

/// @cond HLSL_IMPLEMENTATION
// 頂点バッファを使わず、画面全体を覆う三角形を一枚出す。
float4 main(uint vertexId : SV_VertexID) : SV_POSITION
{
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    return float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
}

/// @endcond
