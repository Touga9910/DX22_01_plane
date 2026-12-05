#include "SceneObjectFactory.h"

#include "GameRuntime.h"
#include "Texture2DFactory.h"

// 現在の Game のワールドへ画面UI用オブジェクトを登録し、その Texture2D を借用する。
Texture2D* SceneObjectFactory::CreateTexture2D()
{
    return Texture2DFactory::Create(GameRuntime::CurrentGame());
}
