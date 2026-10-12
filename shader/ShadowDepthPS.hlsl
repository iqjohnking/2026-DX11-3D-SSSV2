// V1 と同じく深度のみを書き込み、カメラ距離の透過は投影へ適用しない。
float main(float4 position : SV_POSITION) : SV_Target
{
    return position.z;
}
