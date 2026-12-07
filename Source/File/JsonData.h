#pragma once

#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <nlohmann/json.hpp>
#include <SimpleMath.h>

/// 設定ファイルの読み込みと検証に使う。失敗時の例外には、原因に応じてファイル名や鍵の位置を含める。
namespace JsonData
{
    /// AssetPath で素材パスを解決し、UTF-8 の JSON を読み込む。
    nlohmann::json LoadAsset(const std::string& assetPath);
    void RequireFormatVersion(const nlohmann::json& document, int version, const std::string& context);
    void RequireObject(const nlohmann::json& value, const std::string& context);
    /// 指定キーのオブジェクトを借用で返す。キーがない場合や型が違う場合は例外を投げる。
    const nlohmann::json& Object(const nlohmann::json& parent, const char* key, const std::string& context);
    /// 許可されていない鍵があれば例外を投げる。isAllRequired が true なら全ての鍵が必要。
    void CheckKeys(
        const nlohmann::json& object,
        std::initializer_list<const char*> keys,
        bool isAllRequired,
        const std::string& context);

    /// 許可されていない鍵があれば例外を投げる。isAllRequired が true なら全ての鍵が必要。
    void CheckKeys(
        const nlohmann::json& object,
        std::span<const char* const> keys,
        bool isAllRequired,
        const std::string& context);

    /// 鍵があれば値を読み取る。鍵がなければ出力を変更しない。
    void Read(const nlohmann::json& object, const char* key, float& value, const std::string& context);
    /// 鍵があれば値を読み取る。鍵がなければ出力を変更しない。
    void Read(const nlohmann::json& object, const char* key, double& value, const std::string& context);
    /// 鍵があれば値を読み取る。鍵がなければ出力を変更しない。
    void Read(const nlohmann::json& object, const char* key, int& value, const std::string& context);
    /// 鍵があれば値を読み取る。鍵がなければ出力を変更しない。
    void Read(const nlohmann::json& object, const char* key, bool& isValue, const std::string& context);
    /// 鍵があれば値を読み取る。鍵がなければ出力を変更しない。
    void Read(const nlohmann::json& object, const char* key, std::string& value, const std::string& context);
    /// 鍵があれば値を読み取る。鍵がなければ出力を変更しない。
    void Read(
        const nlohmann::json& object,
        const char* key,
        DirectX::SimpleMath::Vector3& value,
        const std::string& context);
    /// 鍵があれば値を読み取る。鍵がなければ出力を変更しない。
    void Read(
        const nlohmann::json& object,
        const char* key,
        DirectX::SimpleMath::Color& value,
        const std::string& context);

    /// Read の後に範囲を確認する。鍵がない場合も現在の value を確認する。
    void ReadPositive(const nlohmann::json& object, const char* key, float& value, const std::string& context);
    /// 鍵があれば読み、鍵の有無にかかわらず値が 0 以上であることを確認する。
    void ReadNonNegative(const nlohmann::json& object, const char* key, float& value, const std::string& context);
    /// RGBA の各成分が 0～1 であることを確認する。
    void ReadColor01(
        const nlohmann::json& object,
        const char* key,
        DirectX::SimpleMath::Color& value,
        const std::string& context);
    /// リニア RGB の色に負の成分があるか。
    bool HasNegativeComponent(const DirectX::SimpleMath::Vector3& color);

    /// 設定元のファイル名や鍵を追加しても、見出しは一度だけ付ける。
    std::string DescribeError(const std::string& context, std::string_view detail);
    [[noreturn]] void Fail(const std::string& context, const std::string& message);

    /// float を、同じ float に戻せる最短の十進表記を経由して double に変換する。JSON へ代入するために使う。
    double Number(float value);
    nlohmann::ordered_json Numbers(const DirectX::SimpleMath::Vector3& value);
    nlohmann::ordered_json Numbers(const DirectX::SimpleMath::Color& value);
    /// defaults と各項目の差分で持つ設定の書き出し。defaults と同じ値は項目から消し、違う値だけを書く。
    void WriteDiff(nlohmann::ordered_json& entry, const nlohmann::ordered_json& defaults, const char* key, const nlohmann::ordered_json& value);
    /// entry から defaults と同じ値を消す。入れ子のオブジェクトは再帰で比べ、空になれば消す。
    /// 配列は全体を比較する。同じ配列は消し、異なる配列は要素を変えずに残す。
    void RemoveDefaults(nlohmann::ordered_json& entry, const nlohmann::ordered_json& defaults);

    /// 文字列と列挙値の対応表で読み取る。
    template <typename T>
    void ReadEnum(
        const nlohmann::json& object,
        const char* key,
        T& value,
        std::initializer_list<std::pair<const char*, T>> names,
        const std::string& context)
    {
        if (!object.contains(key)) return;

        std::string name;
        Read(object, key, name, context);
        for (const auto& [text, entry] : names)
        {
            if (name == text)
            {
                value = entry;
                return;
            }
        }
        Fail(context + "." + key, "unknown value \"" + name + "\".");
    }
}
