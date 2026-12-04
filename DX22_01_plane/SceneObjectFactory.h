#pragma once

class Texture2D;

// UIコードにGameを公開せず、現在のシーンが所有するオブジェクトを生成する.
class SceneObjectFactory final
{
public:
    static Texture2D* CreateTexture2D();

    /// <summary>
    /// 静的なシーンオブジェクト生成インターフェースのインスタンス化を禁止する。
    /// </summary>
    SceneObjectFactory() = delete;
};
