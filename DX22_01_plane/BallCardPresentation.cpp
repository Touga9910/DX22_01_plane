#include "BallCardPresentation.h"
#include "PlayerBallData.h"
#include "PlayerBallText.h"
#include "IllustratedUi.h"
#include "CombatOverlayDrawing.h"
#include "Renderer.h"
#include "imgui/imgui.h"
#include "stb_image.h"

#pragma execution_character_set("utf-8")

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <vector>
#include <utility>
#include <wrl/client.h>

namespace BallCardPresentation
{
namespace
{
	struct BallCardTexture
	{
		Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
		int width = 0;
		int height = 0;
		// 枠ごとの透明余白を除いた表示領域。通常画像は全体を使う。
		ImVec2 uvMin = ImVec2(0.0f, 0.0f);
		ImVec2 uvMax = ImVec2(1.0f, 1.0f);

		/// <summary>
		/// テクスチャのビューと正の画像寸法が揃っているかを確認する。
		/// </summary>
		bool IsValid() const noexcept
		{
			return view != nullptr && width > 0 && height > 0;
		}
	};

	class BallCardArtResources final
	{
	public:
		/// <summary>
		/// ボールカードの背景・枠・アイコンの画像を初回だけ読み込む。
		/// </summary>
		void Load(bool grayscale = false)
		{
			if (m_LoadAttempted)
			{
				return;
			}
			m_LoadAttempted = true;

			LoadTexture("assets/UI/Cards/card_base.png", m_Base, grayscale);
			LoadTexture("assets/UI/Cards/frame_generic.png", m_Frames[CategoryIndex(BallCategory::Standard)], grayscale);
			LoadTexture("assets/UI/Cards/frame_heavy.png", m_Frames[CategoryIndex(BallCategory::Heavy)], grayscale);
			LoadTexture("assets/UI/Cards/frame_pierce.png", m_Frames[CategoryIndex(BallCategory::Pierce)], grayscale);
			LoadTexture("assets/UI/Cards/frame_reflect.png", m_Frames[CategoryIndex(BallCategory::Bounce)], grayscale);
			LoadTexture("assets/UI/Cards/frame_anchor.png", m_Frames[CategoryIndex(BallCategory::Anchor)], grayscale);
			LoadTexture("assets/UI/Cards/card_heavy.png", m_Icons[CategoryIndex(BallCategory::Heavy)], grayscale);
			LoadTexture("assets/UI/Cards/card_pierce.png", m_Icons[CategoryIndex(BallCategory::Pierce)], grayscale);
			LoadTexture("assets/UI/Cards/card_reflect.png", m_Icons[CategoryIndex(BallCategory::Bounce)], grayscale);
			LoadTexture("assets/UI/Cards/card_anchor_green.png", m_Icons[CategoryIndex(BallCategory::Anchor)], grayscale);
		}

		/// <summary>
		/// カードの画像リソースと読み込み済みフラグを初期状態に戻す。
		/// </summary>
		void Reset()
		{
			m_Base = {};
			m_Frames = {};
			m_Icons = {};
			m_ResourceIcons = {};
			m_ResourceIconLoadAttempted = {};
			m_LoadAttempted = false;
		}

		/// <summary>
		/// 有効なカード背景テクスチャへのポインターを返す。
		/// </summary>
		const BallCardTexture* Base() const noexcept
		{
			return m_Base.IsValid() ? &m_Base : nullptr;
		}

		/// <summary>
		/// ボール種別に対応する有効なカード枠テクスチャへのポインターを返す。
		/// </summary>
		const BallCardTexture* Frame(BallCategory category) const noexcept
		{
			const BallCardTexture& texture = m_Frames[CategoryIndex(category)];
			return texture.IsValid() ? &texture : nullptr;
		}

		/// <summary>
		/// ボール種別に対応する有効なアイコンテクスチャへのポインターを返す。
		/// </summary>
		const BallCardTexture* Icon(BallCategory category) const noexcept
		{
			const BallCardTexture& texture = m_Icons[CategoryIndex(category)];
			return texture.IsValid() ? &texture : nullptr;
		}

		/// <summary>
		/// 説明文の資源アイコンだけを必要になった時点で灰色画像として保持する。
		/// </summary>
		const BallCardTexture* GrayscaleResourceIcon(CombatOverlayDrawing::CombatIconKind kind)
		{
			using CombatOverlayDrawing::CombatIconKind;
			const std::size_t index = static_cast<std::size_t>(kind) -
				static_cast<std::size_t>(CombatIconKind::ResourceHeavy);
			static constexpr std::array<const char*, 5> paths = {
				"assets/UI/Combat/resource_heavy.png",
				"assets/UI/Combat/resource_pierce.png",
				"assets/UI/Combat/resource_reflect.png",
				"assets/UI/Combat/resource_anchor.png",
				"assets/UI/Combat/resource_enemy_anchor.png",
			};
			if (index >= paths.size()) return nullptr;
			if (!m_ResourceIconLoadAttempted[index])
			{
				m_ResourceIconLoadAttempted[index] = true;
				// 戦闘HUDと同じく余白を含む画像全体を使い、位置とサイズを保つ。
				LoadTexture(paths[index], m_ResourceIcons[index], true, false);
			}
			const auto& texture = m_ResourceIcons[index];
			return texture.IsValid() ? &texture : nullptr;
		}

	private:
		/// <summary>
		/// ボール種別を枠とアイコンの配列インデックスに変換する。
		/// </summary>
		static constexpr std::size_t CategoryIndex(BallCategory category) noexcept
		{
			switch (category)
			{
			case BallCategory::Heavy: return 1;
			case BallCategory::Pierce: return 2;
			case BallCategory::Bounce: return 3;
			case BallCategory::Anchor: return 4;
			default: return 0;
			}
		}

		/// <summary>
		/// カード画像を読み込み、描画に使うDirect3Dのテクスチャビューを作る。
		/// </summary>
		static bool LoadTexture(const char* path, BallCardTexture& destination,
			bool grayscale = false, bool trimPadding = true)
		{
			int channels = 0;
			unsigned char* pixels = stbi_load(
				path,
				&destination.width,
				&destination.height,
				&channels,
				STBI_rgb_alpha);
			if (pixels == nullptr)
			{
				std::cerr << "Ball card texture load failed: " << path << '\n';
				destination = {};
				return false;
			}

			// 空または単色の外周の行と列だけを切り詰める。画像の内部には踏み込まず、
			// 書き出し時の透明な余白や不透明な黒い隙間を除去するため、
			// 枠の装飾とアンチエイリアスのかかった輪郭を保持できる。
			if (trimPadding)
			{
				const bool frameTexture =
					std::string(path).find("frame_") != std::string::npos;
				int left = destination.width;
				int top = destination.height;
				int right = -1;
				int bottom = -1;
				for (int y = 0; y < destination.height; ++y)
				{
					for (int x = 0; x < destination.width; ++x)
					{
						const std::size_t offset =
							(static_cast<std::size_t>(y) * destination.width + x) * 4u;
						const bool visible = pixels[offset + 3u] >= 32u;
						const bool nearBlack = pixels[offset] <= 3u &&
							pixels[offset + 1u] <= 3u && pixels[offset + 2u] <= 3u;
						if (!visible || (!frameTexture && nearBlack))
							continue;
						left = (std::min)(left, x);
						top = (std::min)(top, y);
						right = (std::max)(right, x);
						bottom = (std::max)(bottom, y);
					}
				}
				if (right >= left && bottom >= top)
				{
					// 縁のアンチエイリアスを切り落とさないように2px残す。
					left = (std::max)(0, left - 2);
					top = (std::max)(0, top - 2);
					right = (std::min)(destination.width - 1, right + 2);
					bottom = (std::min)(destination.height - 1, bottom + 2);
					destination.uvMin = ImVec2(
						static_cast<float>(left) / destination.width,
						static_cast<float>(top) / destination.height);
					destination.uvMax = ImVec2(
						static_cast<float>(right + 1) / destination.width,
						static_cast<float>(bottom + 1) / destination.height);
				}
			}

			ID3D11Device* device = Renderer::GetDevice();
			if (device == nullptr)
			{
				stbi_image_free(pixels);
				destination = {};
				return false;
			}

			if (grayscale)
			{
				// 輝度へ変換した別テクスチャを作る。原本と透明度は変更しない。
				const std::size_t byteCount = static_cast<std::size_t>(destination.width) * destination.height * 4u;
				for (std::size_t offset = 0; offset < byteCount; offset += 4u)
				{
					const auto gray = static_cast<unsigned char>(
						(54u * pixels[offset] + 183u * pixels[offset + 1u] + 19u * pixels[offset + 2u]) / 256u);
					pixels[offset] = pixels[offset + 1u] = pixels[offset + 2u] = gray;
				}
			}

			D3D11_TEXTURE2D_DESC description{};
			description.Width = static_cast<UINT>(destination.width);
			description.Height = static_cast<UINT>(destination.height);
			description.MipLevels = 1;
			description.ArraySize = 1;
			description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			description.SampleDesc.Count = 1;
			description.Usage = D3D11_USAGE_IMMUTABLE;
			description.BindFlags = D3D11_BIND_SHADER_RESOURCE;

			D3D11_SUBRESOURCE_DATA initialData{};
			initialData.pSysMem = pixels;
			initialData.SysMemPitch = description.Width * 4;

			Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
			HRESULT result = device->CreateTexture2D(
				&description,
				&initialData,
				texture.GetAddressOf());
			if (SUCCEEDED(result))
			{
				result = device->CreateShaderResourceView(
					texture.Get(),
					nullptr,
					destination.view.GetAddressOf());
			}
			stbi_image_free(pixels);
			if (FAILED(result))
			{
				std::cerr << "Ball card texture GPU upload failed: " << path << '\n';
				destination = {};
				return false;
			}
			return true;
		}

		bool m_LoadAttempted = false;
		BallCardTexture m_Base;
		std::array<BallCardTexture, 5> m_Frames{};
		std::array<BallCardTexture, 5> m_Icons{};
		std::array<BallCardTexture, 5> m_ResourceIcons{};
		std::array<bool, 5> m_ResourceIconLoadAttempted{};
	};

	/// <summary>
	/// ボールカードの画像を保有する共有リソースを返す。
	/// </summary>
	BallCardArtResources& GetBallCardArtResources(bool grayscale = false)
	{
		static BallCardArtResources resources;
		static BallCardArtResources grayscaleResources;
		return grayscale ? grayscaleResources : resources;
	}

	/// <summary>
	/// このカードが追加した図形と文字の頂点だけを灰色にし、透明度を保持する。
	/// </summary>
	void GrayscaleCardVertices(ImDrawList* drawList, int firstVertex)
	{
		for (int index = firstVertex; index < drawList->VtxBuffer.Size; ++index)
		{
			auto& color = drawList->VtxBuffer[index].col;
			const ImU32 red = (color >> IM_COL32_R_SHIFT) & 0xffu;
			const ImU32 green = (color >> IM_COL32_G_SHIFT) & 0xffu;
			const ImU32 blue = (color >> IM_COL32_B_SHIFT) & 0xffu;
			const ImU32 gray = (54u * red + 183u * green + 19u * blue) / 256u;
			color = (color & (0xffu << IM_COL32_A_SHIFT)) |
				(gray << IM_COL32_R_SHIFT) | (gray << IM_COL32_G_SHIFT) | (gray << IM_COL32_B_SHIFT);
		}
	}

	/// <summary>
	/// Direct3DのテクスチャビューをImGuiで使う参照に変換する。
	/// </summary>
	ImTextureRef MakeTextureReference(const BallCardTexture& texture)
	{
		return ImTextureRef(static_cast<ImTextureID>(
			reinterpret_cast<std::uintptr_t>(texture.view.Get())));
	}

	/// <summary>
	/// 画像の縦横比を保ち、指定範囲を埋めるように画像を切り抜いて描画する。
	/// </summary>
	void DrawTextureCover(
		ImDrawList* drawList,
		const BallCardTexture& texture,
		const ImVec2& minimum,
		const ImVec2& maximum,
		ImU32 tint = IM_COL32_WHITE)
	{
		if (drawList == nullptr || !texture.IsValid())
			return;

		const float targetWidth = (std::max)(1.0f, maximum.x - minimum.x);
		const float targetHeight = (std::max)(1.0f, maximum.y - minimum.y);
		const float uvWidth = texture.uvMax.x - texture.uvMin.x;
		const float uvHeight = texture.uvMax.y - texture.uvMin.y;
		const float sampleWidth = (std::max)(1.0f, texture.width * uvWidth);
		const float sampleHeight = (std::max)(1.0f, texture.height * uvHeight);
		const float sourceAspect = sampleWidth / sampleHeight;
		const float targetAspect = targetWidth / targetHeight;
		ImVec2 uvMinimum = texture.uvMin;
		ImVec2 uvMaximum = texture.uvMax;

		if (targetAspect > sourceAspect)
		{
			const float visibleHeight = sourceAspect / targetAspect;
			const float cropped = uvHeight * (1.0f - visibleHeight) * 0.5f;
			uvMinimum.y += cropped;
			uvMaximum.y -= cropped;
		}
		else
		{
			const float visibleWidth = targetAspect / sourceAspect;
			const float cropped = uvWidth * (1.0f - visibleWidth) * 0.5f;
			uvMinimum.x += cropped;
			uvMaximum.x -= cropped;
		}

		drawList->AddImage(
			MakeTextureReference(texture),
			minimum,
			maximum,
			uvMinimum,
			uvMaximum,
			tint);
	}

	/// <summary>
	/// 画像の縦横比を保ち、指定範囲の中央に画像全体を収めて描画する。
	/// </summary>
	void DrawTextureContain(
		ImDrawList* drawList,
		const BallCardTexture& texture,
		const ImVec2& minimum,
		const ImVec2& maximum,
		ImU32 tint = IM_COL32_WHITE)
	{
		if (drawList == nullptr || !texture.IsValid())
		{
			return;
		}

		const float areaWidth = (std::max)(1.0f, maximum.x - minimum.x);
		const float areaHeight = (std::max)(1.0f, maximum.y - minimum.y);
		const float sampleWidth = (std::max)(1.0f,
			texture.width * (texture.uvMax.x - texture.uvMin.x));
		const float sampleHeight = (std::max)(1.0f,
			texture.height * (texture.uvMax.y - texture.uvMin.y));
		const float scale = (std::min)(
			areaWidth / sampleWidth,
			areaHeight / sampleHeight);
		const ImVec2 drawnSize(
			sampleWidth * scale,
			sampleHeight * scale);
		const ImVec2 offset(
			(areaWidth - drawnSize.x) * 0.5f,
			(areaHeight - drawnSize.y) * 0.5f);
		drawList->AddImage(
			MakeTextureReference(texture),
			ImVec2(minimum.x + offset.x, minimum.y + offset.y),
			ImVec2(minimum.x + offset.x + drawnSize.x, minimum.y + offset.y + drawnSize.y),
			texture.uvMin,
			texture.uvMax,
			tint);
	}

	struct BallCardLayout
	{
		static constexpr float AspectWidth = 3.0f;
		static constexpr float AspectHeight = 4.0f;
		static constexpr float NameLeft = 0.12f;
		static constexpr float NameTop = 0.066f;
		static constexpr float NameRight = 0.88f;
		static constexpr float NameBottom = 0.160f;
		static constexpr float DescriptionLeft = 0.09f;
		static constexpr float DescriptionTop = 0.535f;
		static constexpr float DescriptionRight = 0.91f;
		// 下端の装飾が最も高い枠に合わせ、全カテゴリで文字の高さをそろえる。
		static constexpr float RoleCenterY = 0.90f;
	};
}

/// <summary>
/// 共有のカード画像リソースを読み込む。
/// </summary>
void LoadResources() { GetBallCardArtResources().Load(); }

/// <summary>
/// 共有のカード画像リソースを解放する。
/// </summary>
void ResetResources()
{
    GetBallCardArtResources().Reset();
    GetBallCardArtResources(true).Reset();
}

/// <summary>
/// ボール種別のアイコンを表示し、必要に応じてグレースケール画像を使う。
/// </summary>
void DrawBallIcon(const PlayerBallData& ball, const ImVec2& position, const ImVec2& size, bool grayscale)
{
    if (grayscale && ball.category != BallCategory::Standard)
    {
        const char* path = ball.category == BallCategory::Heavy ? "assets/UI/Cards/card_heavy.png" :
            ball.category == BallCategory::Pierce ? "assets/UI/Cards/card_pierce.png" :
            ball.category == BallCategory::Bounce ? "assets/UI/Cards/card_reflect.png" : "assets/UI/Cards/card_anchor_green.png";
        IllustratedUi::Image(ImGui::GetWindowDrawList(), path, position,
            ImVec2(position.x + size.x, position.y + size.y), IM_COL32_WHITE, true, true);
        return;
    }
    auto& art = GetBallCardArtResources();
    art.Load();
    auto* draw = ImGui::GetWindowDrawList();
    if (const auto* icon = art.Icon(ball.category))
        DrawTextureContain(draw, *icon, position, ImVec2(position.x + size.x, position.y + size.y));
    else
    {
        auto color = PlayerBallText::GetColor(ball);
        if (grayscale) color = {0.6f, 0.6f, 0.6f};
        const ImVec2 center(position.x + size.x * 0.5f, position.y + size.y * 0.5f);
        const float radius = (std::min)(size.x, size.y) * 0.43f;
        draw->AddCircleFilled(center, radius + 3, grayscale ? IM_COL32(35, 35, 35, 255) : IM_COL32(40, 26, 47, 255));
        draw->AddCircleFilled(center, radius, ImGui::ColorConvertFloat4ToU32(ImVec4(color[0], color[1], color[2], 1)));
        draw->AddCircle(center, radius, grayscale ? IM_COL32(220, 220, 220, 255) : IM_COL32(255, 233, 170, 255), 0, 2);
        draw->AddCircleFilled(ImVec2(center.x - radius * 0.3f, center.y - radius * 0.35f),
            radius * 0.23f, IM_COL32(255, 255, 255, 220));
    }
}

	/// <summary>
	/// ボールカードを描画し、操作可能な場合は選択と詳細表示の入力を受け取る。
	/// </summary>
	static BallCardInteraction DrawBallCard(
		const PlayerBallData& ball,
		int index,
		int attack,
		const ImVec2& position,
		const ImVec2& size,
		bool selected,
		bool held,
		bool interactive,
		bool grayscale)
	{
		BallCardInteraction interaction;
		ImDrawList* drawList = ImGui::GetWindowDrawList();
		const int firstVertex = drawList->VtxBuffer.Size;
		BallCardArtResources& art = GetBallCardArtResources(grayscale);
		art.Load(grayscale);
		const auto ballColor = PlayerBallText::GetColor(ball);
		const ImU32 accent = ImGui::ColorConvertFloat4ToU32(
			ImVec4(ballColor[0], ballColor[1], ballColor[2], 1.0f));
		const ImU32 borderColor = selected
			? IM_COL32(255, 221, 118, 255)
			: (held ? IM_COL32(91, 222, 205, 255) : IM_COL32(92, 105, 126, 210));
		const ImVec2 cardMax(position.x + size.x, position.y + size.y);
		const float layoutScale = size.x / 252.0f;
		const float readableScale = (std::max)(0.78f, layoutScale);
		const float cornerRadius = 12.0f * layoutScale;
		const float footerHeight = 30.0f * readableScale;

		drawList->AddRectFilled(
			ImVec2(position.x + 5.0f, position.y + 7.0f),
			ImVec2(cardMax.x + 5.0f, cardMax.y + 7.0f),
			IM_COL32(0, 0, 0, 142),
			cornerRadius);
		drawList->PushClipRect(position, cardMax, true);
		if (const BallCardTexture* base = art.Base())
		{
			// 2:3背景はUVを中央クロップし、円形模様を歪ませない。
			DrawTextureCover(drawList, *base, position, cardMax);
		}
		else
		{
			drawList->AddRectFilled(
				position,
				cardMax,
				IM_COL32(10, 31, 34, 246),
				cornerRadius);
		}

		if (const BallCardTexture* icon = art.Icon(ball.category))
		{
			DrawTextureContain(
				drawList,
				*icon,
				ImVec2(
					position.x + size.x * 0.18f,
					position.y + size.y * 0.18f),
				ImVec2(
					cardMax.x - size.x * 0.18f,
					position.y + size.y * 0.53f));
		}

		if (const BallCardTexture* frame = art.Frame(ball.category))
		{
			// 切り詰めた枠全体を標準の 3:4 カードへ対応付ける。以前はここで
			// 領域を埋めるよう切り抜いたため、分類固有の隅の装飾が欠けていた。
			drawList->AddImage(
				MakeTextureReference(*frame), position, cardMax,
				frame->uvMin, frame->uvMax, IM_COL32_WHITE);
		}
		else
		{
			drawList->AddRect(position, cardMax, accent, cornerRadius, 0, 3.0f);
		}

		if (selected || held)
		{
			drawList->AddRect(
				ImVec2(position.x + 3.0f, position.y + 3.0f),
				ImVec2(cardMax.x - 3.0f, cardMax.y - 3.0f),
				borderColor,
				cornerRadius,
				0,
				selected ? 3.0f : 5.0f);
		}
		drawList->PopClipRect();

		bool cardHovered = false;
		if (interactive)
		{
			ImGui::PushID(index);
			ImGui::SetCursorScreenPos(position);
			ImGui::InvisibleButton("ball_card_select", size);
			cardHovered = ImGui::IsItemHovered();
			interaction.select = ImGui::IsItemClicked(ImGuiMouseButton_Left);
			interaction.openDetails = cardHovered &&
				ImGui::IsMouseClicked(ImGuiMouseButton_Right);
			ImGui::PopID();
		}

		const ImVec2 footerPosition(position.x, cardMax.y - footerHeight);
		if (cardHovered)
		{
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			if (!selected)
			{
				drawList->AddRect(
					ImVec2(position.x + 2.0f, position.y + 2.0f),
					ImVec2(cardMax.x - 2.0f, cardMax.y - 2.0f),
					held ? IM_COL32(126, 255, 236, 255) : IM_COL32(224, 239, 255, 245),
					cornerRadius,
					0,
					held ? 3.0f : 2.0f);
			}
		}
		if (selected)
		{
			drawList->AddRect(
				ImVec2(position.x + 1.0f, position.y + 1.0f),
				ImVec2(cardMax.x - 1.0f, cardMax.y - 1.0f),
				IM_COL32(255, 231, 145, 255),
				cornerRadius,
				0,
				4.0f);
		}

		ImFont* font = ImGui::GetFont();
		const float fontSize = ImGui::GetFontSize();
		char text[160]{};

		const auto addText = [drawList, font](
			float textSize,
			const ImVec2& textPosition,
			ImU32 color,
			const char* value,
			float wrapWidth = 0.0f)
		{
			if (value == nullptr)
			{
				return;
			}
			drawList->AddText(
				font,
				textSize,
				ImVec2(textPosition.x + 1.0f, textPosition.y + 1.0f),
				IM_COL32(0, 0, 0, 210),
				value,
				nullptr,
				wrapWidth);
			drawList->AddText(
				font,
				textSize,
				textPosition,
				color,
				value,
				nullptr,
				wrapWidth);
		};
		const auto addCenteredTextInRegion = [&](
			float requestedTextSize,
			const ImVec2& regionMinimum,
			const ImVec2& regionMaximum,
			float y,
			ImU32 color,
			const char* value)
		{
			const float availableWidth =
				(std::max)(1.0f, regionMaximum.x - regionMinimum.x);
			ImVec2 measured = font->CalcTextSizeA(
				requestedTextSize,
				(std::numeric_limits<float>::max)(),
				0.0f,
				value);
			float textSize = requestedTextSize;
			if (measured.x > availableWidth)
			{
				textSize = requestedTextSize * availableWidth / measured.x;
				measured = font->CalcTextSizeA(
					textSize,
					(std::numeric_limits<float>::max)(),
					0.0f,
					value);
			}
			addText(
				textSize,
				ImVec2(
					regionMinimum.x + (availableWidth - measured.x) * 0.5f,
					y),
				color,
				value);
		};

		drawList->PushClipRect(position, cardMax, true);

		// 上部プレートには強化段階を含む表示名を描画する。
		// 座標をカードの縦横比3:4に対する比率で定義し、全軸共通にする。
		const ImVec2 nameMinimum(
			position.x + size.x * BallCardLayout::NameLeft,
			position.y + size.y * BallCardLayout::NameTop);
		const ImVec2 nameMaximum(
			position.x + size.x * BallCardLayout::NameRight,
			position.y + size.y * BallCardLayout::NameBottom);
		drawList->PushClipRect(nameMinimum, nameMaximum, true);
		addCenteredTextInRegion(
			fontSize * 1.02f * readableScale,
			nameMinimum,
			nameMaximum,
			position.y + size.y * 0.088f,
			IM_COL32(255, 255, 255, 255),
			PlayerBallText::GetDisplayName(ball).c_str());
		drawList->PopClipRect();

		const float roleFontSize = fontSize * 0.82f * readableScale;
		const float roleTextY = position.y + size.y * BallCardLayout::RoleCenterY - roleFontSize * 0.5f;
		const ImVec2 descriptionMinimum(
			position.x + size.x * BallCardLayout::DescriptionLeft,
			position.y + size.y * BallCardLayout::DescriptionTop);
		const ImVec2 descriptionMaximum(
			position.x + size.x * BallCardLayout::DescriptionRight,
			(std::min)(footerPosition.y, roleTextY) - 3.0f * layoutScale);
		const float descriptionPadding = size.x * 0.025f;
		const float descriptionTextLeft =
			descriptionMinimum.x + descriptionPadding;
		const float descriptionTextRight =
			descriptionMaximum.x - descriptionPadding;
		drawList->AddRectFilled(
			descriptionMinimum,
			descriptionMaximum,
			IM_COL32(2, 11, 15, 168),
			7.0f * layoutScale);
		drawList->PushClipRect(descriptionMinimum, descriptionMaximum, true);

		const float attackTextY = descriptionMinimum.y + descriptionPadding;
		sprintf_s(text, PlayerBallText::Utf8(u8"攻撃 %d  /  追突 %d"), attack, ball.status.impactAttack);
		addText(
			fontSize * 0.76f * readableScale,
			ImVec2(descriptionTextLeft, attackTextY),
			IM_COL32(247, 229, 163, 255),
			text);
		const float dividerY = attackTextY + fontSize * 0.86f * readableScale;
		drawList->AddLine(
			ImVec2(descriptionTextLeft, dividerY),
			ImVec2(descriptionTextRight, dividerY),
			IM_COL32(92, 111, 121, 190),
			1.0f * layoutScale);
		const auto cardText = PlayerBallText::GetCardText(ball);
		const ImVec2 bodyMinimum(descriptionTextLeft, dividerY + 4.0f * readableScale);
		const ImVec2 bodyMaximum(descriptionTextRight, descriptionMaximum.y - descriptionPadding);
		const float bodyWidth = (std::max)(1.0f, bodyMaximum.x - bodyMinimum.x);
		const float bodyHeight = (std::max)(1.0f, bodyMaximum.y - bodyMinimum.y);
		using Resource = PlayerBallText::CardResource;
		using Term = PlayerBallText::CardTerm;
		struct Piece
		{
			Resource resource;
			Term term;
			std::string text;
			float x, y, width;
			bool common;
			bool image;
		};
		struct Layout
		{
			std::vector<Piece> pieces;
			float height = 0.0f;
			float separatorY = -1.0f;
			bool fits = true;
		};
		// 戦闘HUDのテクスチャを共有。画像がない場合は名前を文字として描画する。
		using namespace CombatOverlayDrawing;
		LoadIcons();
		const auto iconKind = [](Resource resource) {
			switch (resource)
			{
			case Resource::Heavy: return CombatIconKind::ResourceHeavy;
			case Resource::Pierce: return CombatIconKind::ResourcePierce;
			case Resource::Reflection: return CombatIconKind::ResourceReflect;
			case Resource::EnemyAnchor: return CombatIconKind::ResourceEnemyAnchor;
			case Resource::PlayerAnchor: return CombatIconKind::ResourceAnchor;
			default: return CombatIconKind::Count;
			}
		};
		const auto measure = [&](const std::string& value, float textSize) {
			return font->CalcTextSizeA(textSize, (std::numeric_limits<float>::max)(),
				0.0f, value.c_str()).x;
		};
		// UTF-8文字境界で折り返す。アイコン＋数値とASCIIの数値列は一体として扱う。
		const auto buildLayout = [&](float textSize) {
			Layout layout;
			const float lineHeight = textSize * 1.13f;
			const float iconSize = textSize * 1.04f;
			const float iconGap = textSize * .12f;
			float x = 0.0f, y = 0.0f;
			const auto nextLine = [&]() { x = 0.0f; y += lineHeight; };
			const auto add = [&](Resource resource, std::string value, bool common, bool image, Term term = Term::None) {
				const float width = measure(value,textSize) + (image ? iconSize + iconGap : 0.0f);
				if (x > .001f && x + width > bodyWidth) nextLine();
				if (width > bodyWidth + .01f) layout.fits = false;
				if (!image && resource == Resource::None && term == Term::None && !layout.pieces.empty())
				{
					auto& last = layout.pieces.back();
					if (last.resource == Resource::None && last.term == Term::None && last.y == y && last.common == common)
					{
						last.text += value; last.width += width; x += width; return;
					}
				}
				layout.pieces.push_back({resource,term,std::move(value),x,y,width,common,image});
				x += width;
			};
			const auto block = [&](const PlayerBallText::CardTextSpans& spans, bool common) {
				// 通常文を連結してから分割し、数値がspan境界で分割されないようにする。
				std::string pending;
				const auto flush = [&]() {
					for (std::size_t i=0; i<pending.size();)
					{
						const unsigned char lead = static_cast<unsigned char>(pending[i]);
						if (lead == '\n') { nextLine(); ++i; continue; }
						std::size_t count = 1;
						if (lead < 0x80)
						{
							if (lead != ' ')
								while (i+count<pending.size())
								{
									const unsigned char ch=static_cast<unsigned char>(pending[i+count]);
									if(ch>=0x80 || ch==' ' || ch=='\n') break;
									++count;
								}
						}
						else count = lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
						count=(std::min)(count,pending.size()-i);
						if (!(lead==' ' && x==0.0f))
							add(Resource::None,pending.substr(i,count),common,false);
						i+=count;
					}
					pending.clear();
				};
				for (const auto& span : spans)
				{
					if (span.resource == Resource::None && span.term == Term::None)
					{
						pending += span.text;
						continue;
					}
					flush();
					if (span.term != Term::None)
					{
						add(Resource::None, span.text, common, false, span.term);
						continue;
					}
					const bool image = HasCombatIcon(iconKind(span.resource));
					std::string value=span.text;
					if (!image) value=std::string(PlayerBallText::ResourceName(span.resource))+value;
					add(span.resource,std::move(value),common,image);
				}
				flush();
			};
			block(cardText.effect,false);
			if (!cardText.common.empty())
			{
				nextLine();
				layout.separatorY=y+textSize*.04f;
				y+=textSize*.20f;
				block(cardText.common,true);
			}
			layout.height=y+lineHeight;
			layout.fits=layout.fits && layout.height <= bodyHeight+.01f;
			return layout;
		};
		float textSize = fontSize * .76f * readableScale;
		// 小型カードでも過度に文字を縮めない。収まらない場合は末尾の詳細案内を表示し、
		// 拡大カード・右クリック詳細・本文ホバーで全文を確認できるようにする。
		const float minimumTextSize = (std::min)(textSize, (std::max)(7.0f,fontSize*.54f*readableScale));
		Layout layout = buildLayout(textSize);
		if (!layout.fits && textSize > minimumTextSize)
		{
			float upper = textSize;
			textSize = minimumTextSize;
			layout = buildLayout(textSize);
			if (layout.fits)
			{
				while (upper - textSize > .35f)
				{
					const float trialSize = (upper + textSize) * .5f;
					auto trial = buildLayout(trialSize);
					if (trial.fits)
					{
						textSize = trialSize;
						layout = std::move(trial);
					}
					else
						upper = trialSize;
				}
			}
		}
		const bool abbreviated=!layout.fits;
		const float lineHeight=textSize*1.13f;
		const float bottom=bodyMaximum.y-(abbreviated ? lineHeight : 0.0f);
		if (layout.separatorY >= 0.0f && bodyMinimum.y+layout.separatorY<bottom)
			drawList->AddLine(ImVec2(bodyMinimum.x,bodyMinimum.y+layout.separatorY),
				ImVec2(bodyMaximum.x,bodyMinimum.y+layout.separatorY),IM_COL32(92,111,121,135));
		const float iconSize=textSize*1.04f, iconGap=textSize*.12f;
		Resource hoveredResource=Resource::None;
		Term hoveredTerm = Term::None;
		const bool mayHover=ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
			ImGui::IsMouseHoveringRect(bodyMinimum,bodyMaximum);
		for (const auto& piece : layout.pieces)
		{
			const ImVec2 lo(bodyMinimum.x+piece.x,bodyMinimum.y+piece.y);
			const ImVec2 hi(lo.x+piece.width,lo.y+lineHeight);
			if (hi.y>bottom+.01f) break;
			if (hi.x > bodyMaximum.x + .01f) continue;
			const ImU32 color = piece.term != Term::None ? IM_COL32(126,229,245,255) :
				piece.common ? IM_COL32(178,201,198,255) : IM_COL32(216,228,235,255);
			if (piece.image)
			{
				if (grayscale)
				{
					if (const auto* resourceIcon = art.GrayscaleResourceIcon(iconKind(piece.resource)))
						DrawTextureContain(drawList, *resourceIcon, lo, ImVec2(lo.x+iconSize,lo.y+iconSize));
				}
				else
					DrawCombatIcon(drawList,iconKind(piece.resource),lo,ImVec2(lo.x+iconSize,lo.y+iconSize));
				addText(textSize,ImVec2(lo.x+iconSize+iconGap,lo.y),color,piece.text.c_str());
			}
			else
				addText(textSize,lo,color,piece.text.c_str());
			if ((piece.resource != Resource::None || piece.term != Term::None) &&
				mayHover && ImGui::IsMouseHoveringRect(lo,hi))
			{
				hoveredResource=piece.resource;
				hoveredTerm = piece.term;
				drawList->AddLine(ImVec2(lo.x,hi.y-1),ImVec2(hi.x,hi.y-1),IM_COL32(75,221,255,230));
			}
		}
		const char* moreText = PlayerBallText::Utf8(u8"… 全文");
		if (abbreviated && bottom >= bodyMinimum.y)
			addText(textSize, ImVec2(bodyMinimum.x, bottom), IM_COL32(126,229,245,255), moreText);
		const bool hoveredMore = abbreviated && mayHover &&
			ImGui::IsMouseHoveringRect(ImVec2(bodyMinimum.x, bottom),
				ImVec2(bodyMinimum.x + measure(moreText, textSize), bodyMaximum.y));

		// 元のカードの入力矩形は変更しない。アイコン用のInvisibleButtonも追加しない。
		// 報酬・ショップのホバー拡大との競合を避けるため、アイコン説明は優先表示する。
		if (mayHover && (hoveredResource != Resource::None || hoveredTerm != Term::None || hoveredMore) &&
			!ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsMouseClicked(ImGuiMouseButton_Right))
		{
			IllustratedUi::CardTextHoverState() = {ImGui::GetFrameCount(), ImGui::GetCurrentContext(), true};
			if (ImGui::BeginTooltip())
			{
				ImGui::PushTextWrapPos(ImGui::GetFontSize()*28.0f);
				if (hoveredResource!=Resource::None)
				{
					ImGui::TextColored(ImVec4(.28f,.91f,1.0f,1.0f),"%s",PlayerBallText::ResourceName(hoveredResource));
					ImGui::Separator();
					ImGui::TextWrapped("%s",PlayerBallText::ResourceHelp(hoveredResource));
				}
				if (hoveredTerm != Term::None)
				{
					ImGui::TextColored(ImVec4(.28f,.91f,1.0f,1.0f), "%s", PlayerBallText::TermName(hoveredTerm));
					ImGui::Separator();
					ImGui::TextWrapped("%s", PlayerBallText::TermHelp(hoveredTerm, ball.status).c_str());
				}
				if (hoveredMore)
				{
					ImGui::TextWrapped("%s",PlayerBallText::GetShortDescription(ball).c_str());
				}
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}
		}

		drawList->PopClipRect();

		// 枠の内側に役割名を重ね、下端の装飾が見える余白を残す。
		const std::string primaryRole = PlayerBallText::GetCardRole(ball.definitionId);
		addCenteredTextInRegion(
			roleFontSize,
			descriptionMinimum,
			descriptionMaximum,
			roleTextY,
			IM_COL32_WHITE,
			primaryRole.c_str());

		drawList->PopClipRect();
		if (grayscale) GrayscaleCardVertices(drawList, firstVertex);
		return interaction;
	}

	void DrawBallCardArtwork(const PlayerBallData& ball, int attack,
		const ImVec2& position, const ImVec2& size, bool selected)
	{
		DrawBallCardArtwork(ball, attack, position, size, selected, false);
	}

	void DrawBallCardArtwork(const PlayerBallData& ball, int attack,
		const ImVec2& position, const ImVec2& size, bool selected, bool grayscale)
	{
		DrawBallCard(ball, 0, attack, position, size, selected, false, false, grayscale);
	}

	BallCardInteraction DrawBallSelectionCard(const PlayerBallData& ball, int index, int attack,
		const ImVec2& position, const ImVec2& size, bool selected, bool held)
	{
		return DrawBallCard(ball, index, attack, position, size, selected, held, true, false);
	}

	/// <summary>
	/// 用語を強調表示し、マウスを重ねたときに説明を表示する。
	/// </summary>
	void DrawTermTooltip(const char* term, const char* explanation)
	{
		// 水色＋下線：ホバーできる文字であることを常時示す。
		ImGui::TextColored(ImVec4(0.28f, 0.91f, 1.0f, 1.0f), "%s  [?]", term);
		const ImVec2 minimum = ImGui::GetItemRectMin();
		const ImVec2 maximum = ImGui::GetItemRectMax();
		ImGui::GetWindowDrawList()->AddLine(
			ImVec2(minimum.x, maximum.y - 1.0f),
			ImVec2(maximum.x, maximum.y - 1.0f),
			IM_COL32(75, 221, 255, 215),
			1.3f);
		if (!ImGui::IsItemHovered()) return;
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		ImGui::BeginTooltip();
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
		ImGui::TextColored(ImVec4(0.28f, 0.91f, 1.0f, 1.0f), "%s", term);
		ImGui::Separator();
		ImGui::TextWrapped("%s", explanation);
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}

	/// <summary>
	/// ボール固有の能力、現在の数値、次回強化の情報を詳細ポップアップに表示する。
	/// </summary>
	void DrawBallDetailPopup(const PlayerBallData& ball, int effectiveAttack)
	{
		const BallStatus& status = ball.status;
		const std::string& id = ball.definitionId;
		const ImVec2 start = ImGui::GetCursorScreenPos();
		const ImVec2 available = ImGui::GetContentRegionAvail();

		// 既存の戦闘中カード描画をそのまま使い、同じ縦横比3:4で拡大表示する。
		// 下部の「閉じる」ボタンのために約52px残す。
		float cardHeight = (std::min)(400.0f, (std::max)(300.0f, available.y - 52.0f));
		float cardWidth = cardHeight * (3.0f / 4.0f);
		const float gap = 16.0f;
		if (available.x - cardWidth - gap < 170.0f)
		{
			cardWidth = (std::max)(160.0f, available.x - gap - 170.0f);
			cardHeight = cardWidth * (4.0f / 3.0f);
		}
		const float termPanelWidth = (std::max)(170.0f, available.x - cardWidth - gap);

		// 画像素材は従来のDrawBallSelectionCardがそのまま描画する。
		// 詳細画面内のクリックは選択へ反映しない。
		(void)DrawBallSelectionCard(
			ball, -10000, effectiveAttack, start,
			ImVec2(cardWidth, cardHeight), false, false);

		// 元のカードの右側に用語パネルを出す。
		ImGui::SetCursorScreenPos(ImVec2(start.x + cardWidth + gap, start.y));
		if (ImGui::BeginChild("##detail_card_terms",
			ImVec2(termPanelWidth, cardHeight), ImGuiChildFlags_Borders))
		{
			ImGui::TextUnformatted("専門用語・仕様");
			ImGui::TextDisabled("水色の文字をマウスオーバー");
			ImGui::Separator();

			int termCount = 0;
			auto term = [&](const char* label, const char* explanation)
				{
					DrawTermTooltip(label, explanation);
					++termCount;
				};

			using PlayerBallText::CardResource;
			using PlayerBallText::CardTerm;
			const auto abilityTerm = [&](CardTerm value)
				{
					term(PlayerBallText::TermName(value), PlayerBallText::TermHelp(value, status).c_str());
				};
			const auto resourceTerm = [&](CardResource value)
				{
					term(PlayerBallText::ResourceName(value), PlayerBallText::ResourceHelp(value));
				};

			// 共通の表示用語
			term("追突力", "このショット中に敵球同士が衝突したとき、両方の敵に与える基本ダメージ。追加効果と敵の軽減は別途適用します。");
			term("シールド", "このターン中だけHPの代わりにダメージを受ける追加耐久。敵の攻撃後、ターン終了時に消えます。");
			term("攻撃力", "敵への通常攻撃で使用する基本攻撃力。強化や一部の追加効果で増加します。");

			// 重量軸
			if (ball.category == BallCategory::Heavy)
			{
				resourceTerm(CardResource::Heavy);
			}
			if (id == "player_heavy")
				term("重量による押し出し", "質量と押し出し倍率を利用して敵を動かします。重量球は敵の移動距離から重量スタックを生成します。");
			if (id == "player_chain_impact")
				abilityTerm(CardTerm::Shockwave);
			if (id == "player_collision_boost")
				term("衝突強化", "次のショット中の敵同士の衝突ダメージを強化します。重量スタックを3消費できる場合は強い倍率を使い、不足時は弱い1.10倍の効果を使います。");
			if (id == "player_lightweight")
				term("軽量化", "当てた敵の次のノックバックを強める効果。敵への接触により重量スタックも少量獲得します。");

			// 貫通軸
			if (ball.category == BallCategory::Pierce)
				resourceTerm(CardResource::Pierce);
			if (id == "player_pierce" || id == "player_refractive_pierce" ||
				id == "player_pierce_finisher" || id == "player_minion_finisher")
				term("貫通", "敵に当たっても通常衝突のように押し返さず、球が通り抜けます。基本の貫通回数と貫通後の速度維持率はカードの数値に従います。");
			if (id == "player_pierce" || id == "player_refractive_pierce" ||
				id == "player_pierce_finisher" || id == "player_minion_finisher")
				abilityTerm(CardTerm::PierceTrace);
			if (id == "player_pierce")
				term("貫通レリック", "貫通球専用のチャージレリックを持つと、貫通可能回数が1回増え、速度維持率が100%になります。");
			if (id == "player_refractive_pierce")
				term("屈折", "貫通時、その敵の中心に向けて自球の進行方向を変えます。");
			if (id == "player_pierce_finisher")
				term("貫通決着", "そのショットで異なる敵を貫通した数（今回貫通する敵も含む）に応じ、命中時の追加ダメージを増加させます。");
			if (id == "player_minion_finisher")
				term("ミニオン", "過去の貫通痕からショット開始時に発射する攻撃球。新しい痕から順に、貫通スタック1/4/7個目で1/2/3体を射出。各球は射出しきい値より1個多く消費すると攻撃力+1、2個多いと吹き飛ばし×1.5。通常の射出数は貫通痕の本数まで。");
			if (id == "player_minion_finisher")
				term("過充填", "貫通スタック10/12/14個消費で新しい痕から順に各球の攻撃力+1、11/13/15個で吹き飛ばしをさらに×1.25。痕3本と15個の消費で、最新痕から左右へ小型弾を追加し最大5体。効果に寄与しない分は温存します。");

			// 反射軸
			if (ball.category == BallCategory::Bounce)
				resourceTerm(CardResource::Reflection);
			if (id == "player_bounce" || id == "player_cushion_charge" ||
				id == "player_reflection_setup")
				abilityTerm(CardTerm::ValidReflection);
			if (id == "player_ricochet_finisher")
				abilityTerm(CardTerm::Pinball);
			if (id == "player_reflection_setup")
				term("セットアップ", "このボールのショット終了時に準備し、次のショットの最初の有効な壁反射で反射スタックを追加します。");

			// アンカー軸
			if (ball.category == BallCategory::Anchor)
				resourceTerm(CardResource::EnemyAnchor);
			if (id == "player_anchor" || id == "player_anchor_finisher" ||
				id == "player_stop_shield")
				resourceTerm(CardResource::PlayerAnchor);
			if (id == "player_stop_shield")
				term("錨からシールドへの変換", "敵錨スタックを接触ごとに最大5個消費してシールドを得ます。保持上限15、ターン終了時に消えます。消費分は自錨スタックの変換にも加算されます。");
			if (id == "player_anchor_finisher")
				term("錨回収", "最初に接触した敵錨スタック保有敵の全量を消費。自錨スタック0～4で1個につき2、5～9で3、10以上で4ダメージを追加します。閾値以上なら、命中した敵を中心に追加分の半分（切り捨て）のダメージを与えます。");
			if (id == "player_origin_anchor")
				term("始点復帰", "ショット開始時の位置を記憶し、次のターン開始時に元の場所へ戻る能力です。");
			if (id == "player_lightweight" || id == "player_collision_boost" || id == "player_stop_shield" ||
				id == "player_reflection_setup" || id == "player_origin_anchor")
				term("軸所持（軸間支援）", "対象軸のボールがデッキに1個以上あれば、固有の条件を満たしたときに追加スタックを得ます。対象軸の球を撃たなくても発動します。軸間支援による追加生成は全体で1ショット最大2回です。");

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextUnformatted("現在の数値");
			ImGui::Text("攻撃力：%d", effectiveAttack);
			ImGui::Text("質量：%.1f", status.mass);
			if (id == "player_chain_impact")
				ImGui::Text("衝撃波範囲：%.0f", status.chainImpactRadius);
			if (id == "player_minion_finisher")
				ImGui::TextUnformatted("消費上限：15（貫通痕に応じ制限）");
			if (id == "player_collision_boost")
				ImGui::Text("衝突倍率：x%.2f", status.heavyEnemyCollisionMultiplier);
			if (id == "player_ricochet_finisher")
				ImGui::Text("ダメージ段階：%d衝突ごと / 速度維持：%d%%",
					status.pinballCollisionsPerStage,
					static_cast<int>(std::lround(status.pinballSpeedRetention * 100.0f)));
			if (id == "player_anchor_finisher")
				ImGui::TextWrapped("範囲攻撃：敵錨スタック%d個以上消費 / 半径 %.1f",
					status.anchorFinisherAoeThreshold, status.anchorFinisherAoeRadius);
			if (id == "player_stop_shield")
				ImGui::TextWrapped("敵錨スタック1個：%d / シールド上限：%d",
					status.stopShieldPerStack, status.stopShieldCapacity);
			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextUnformatted("次回強化");
			const std::string preview = PlayerBallText::GetUpgradePreview(ball);
			ImGui::TextWrapped("%s", preview.c_str());
		}
		ImGui::EndChild();

		// 呼び出し側の「閉じる」ボタンをカードの下へ配置する。
		ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + cardHeight + 12.0f));
	}
}
