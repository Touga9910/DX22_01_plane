#pragma once

// 安定したライブラリヘッダーだけをキャッシュする。ゲーム用ヘッダーは所属する
// 翻訳単位に残し、ゲームの型を編集してもこのキャッシュが無効にならないようにする。
// 強制インクルードで CRT が解析される前に main.h / Renderer.h と揃える。
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <d3d11.h>
#include <DirectXMath.h>
#include <SimpleMath.h>
#include <wrl/client.h>

#include "json/json.hpp"
