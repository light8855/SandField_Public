#include "TextRenderer.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <vector>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../../IMGUI/imstb_truetype.h"

struct TextRenderer::FontData
{
	std::vector<unsigned char> bytes;
	stbtt_fontinfo info{};
};

namespace
{
	constexpr int kTexturePadding = 4;

	std::vector<int> DecodeUtf8(const std::string& text)
	{
		std::vector<int> codepoints;
		for (size_t i = 0; i < text.size();)
		{
			const unsigned char c = static_cast<unsigned char>(text[i]);
			int codepoint = 0;
			size_t length = 1;
			if (c < 0x80)
			{
				codepoint = c;
			}
			else if ((c & 0xE0) == 0xC0 && i + 1 < text.size())
			{
				codepoint = c & 0x1F;
				length = 2;
			}
			else if ((c & 0xF0) == 0xE0 && i + 2 < text.size())
			{
				codepoint = c & 0x0F;
				length = 3;
			}
			else if ((c & 0xF8) == 0xF0 && i + 3 < text.size())
			{
				codepoint = c & 0x07;
				length = 4;
			}
			else
			{
				codepoints.push_back(0xFFFD);
				++i;
				continue;
			}

			bool valid = true;
			for (size_t j = 1; j < length; ++j)
			{
				const unsigned char continuation = static_cast<unsigned char>(text[i + j]);
				if ((continuation & 0xC0) != 0x80)
				{
					valid = false;
					break;
				}
				codepoint = (codepoint << 6) | (continuation & 0x3F);
			}
			codepoints.push_back(valid ? codepoint : 0xFFFD);
			i += valid ? length : 1;
		}
		return codepoints;
	}
}

bool TextRenderer::LoadFont(const char* fontPath)
{
	delete fontData_;
	fontData_ = nullptr;

	std::ifstream file(fontPath, std::ios::binary | std::ios::ate);
	if (!file.is_open()) return false;

	const std::streamsize size = file.tellg();
	if (size <= 0) return false;
	file.seekg(0, std::ios::beg);

	auto* loaded = new FontData();
	loaded->bytes.resize(static_cast<size_t>(size));
	if (!file.read(reinterpret_cast<char*>(loaded->bytes.data()), size))
	{
		delete loaded;
		return false;
	}

	const int offset = stbtt_GetFontOffsetForIndex(loaded->bytes.data(), 0);
	if (offset < 0 || !stbtt_InitFont(&loaded->info, loaded->bytes.data(), offset))
	{
		delete loaded;
		return false;
	}

	fontData_ = loaded;
	textureDirty_ = true;

	if (vertexBuffer_ == nullptr)
	{
		D3D11_BUFFER_DESC desc{};
		desc.Usage = D3D11_USAGE_DYNAMIC;
		desc.ByteWidth = sizeof(VERTEX_3D) * 4;
		desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		if (FAILED(Renderer::GetDevice()->CreateBuffer(&desc, nullptr, &vertexBuffer_)))
		{
			delete fontData_;
			fontData_ = nullptr;
			return false;
		}
	}

	material_ = {};
	material_.Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	material_.TextureEnable = true;
	return true;
}

void TextRenderer::SetText(const std::string& text)
{
	if (text_ == text) return;
	text_ = text;
	textureDirty_ = true;
}

void TextRenderer::SetFontSize(float fontSize)
{
	fontSize = std::max(1.0f, fontSize);
	if (std::fabs(fontSize_ - fontSize) < 0.01f) return;
	fontSize_ = fontSize;
	textureDirty_ = true;
}

bool TextRenderer::RebuildTexture()
{
	if (!textureDirty_) return texture_ != nullptr;
	textureDirty_ = false;
	SAFE_RELEASE(texture_);
	renderedWidth_ = 0.0f;
	renderedHeight_ = 0.0f;
	if (fontData_ == nullptr || text_.empty()) return false;

	const std::vector<int> codepoints = DecodeUtf8(text_);
	const float scale = stbtt_ScaleForPixelHeight(&fontData_->info, fontSize_);
	int ascent = 0;
	int descent = 0;
	int lineGap = 0;
	stbtt_GetFontVMetrics(&fontData_->info, &ascent, &descent, &lineGap);
	const float lineHeight = std::max(1.0f, (ascent - descent + lineGap) * scale);

	std::vector<float> lineWidths(1, 0.0f);
	int previous = 0;
	for (int codepoint : codepoints)
	{
		if (codepoint == '\n')
		{
			lineWidths.push_back(0.0f);
			previous = 0;
			continue;
		}
		int advance = 0;
		int bearing = 0;
		stbtt_GetCodepointHMetrics(&fontData_->info, codepoint, &advance, &bearing);
		if (previous != 0)
		{
			lineWidths.back() += stbtt_GetCodepointKernAdvance(&fontData_->info, previous, codepoint) * scale;
		}
		lineWidths.back() += advance * scale;
		previous = codepoint;
	}

	const float maxLineWidth = *std::max_element(lineWidths.begin(), lineWidths.end());
	const int textureWidth = std::max(1, static_cast<int>(std::ceil(maxLineWidth)) + kTexturePadding * 2);
	const int textureHeight = std::max(1, static_cast<int>(std::ceil(lineHeight * lineWidths.size())) + kTexturePadding * 2);
	std::vector<unsigned char> alpha(static_cast<size_t>(textureWidth) * textureHeight, 0);

	float penX = static_cast<float>(kTexturePadding);
	float baseline = kTexturePadding + ascent * scale;
	previous = 0;
	for (int codepoint : codepoints)
	{
		if (codepoint == '\n')
		{
			penX = static_cast<float>(kTexturePadding);
			baseline += lineHeight;
			previous = 0;
			continue;
		}

		if (previous != 0)
		{
			penX += stbtt_GetCodepointKernAdvance(&fontData_->info, previous, codepoint) * scale;
		}

		int x0 = 0;
		int y0 = 0;
		int x1 = 0;
		int y1 = 0;
		stbtt_GetCodepointBitmapBox(&fontData_->info, codepoint, scale, scale, &x0, &y0, &x1, &y1);
		const int glyphWidth = x1 - x0;
		const int glyphHeight = y1 - y0;
		if (glyphWidth > 0 && glyphHeight > 0)
		{
			std::vector<unsigned char> glyph(static_cast<size_t>(glyphWidth) * glyphHeight);
			stbtt_MakeCodepointBitmap(&fontData_->info, glyph.data(), glyphWidth, glyphHeight, glyphWidth, scale, scale, codepoint);
			const int dstX = static_cast<int>(std::round(penX)) + x0;
			const int dstY = static_cast<int>(std::round(baseline)) + y0;
			for (int y = 0; y < glyphHeight; ++y)
			{
				for (int x = 0; x < glyphWidth; ++x)
				{
					const int px = dstX + x;
					const int py = dstY + y;
					if (px < 0 || py < 0 || px >= textureWidth || py >= textureHeight) continue;
					unsigned char& dst = alpha[static_cast<size_t>(py) * textureWidth + px];
					dst = std::max(dst, glyph[static_cast<size_t>(y) * glyphWidth + x]);
				}
			}
		}

		int advance = 0;
		int bearing = 0;
		stbtt_GetCodepointHMetrics(&fontData_->info, codepoint, &advance, &bearing);
		penX += advance * scale;
		previous = codepoint;
	}

	std::vector<unsigned char> rgba(static_cast<size_t>(textureWidth) * textureHeight * 4);
	for (size_t i = 0; i < alpha.size(); ++i)
	{
		rgba[i * 4 + 0] = 255;
		rgba[i * 4 + 1] = 255;
		rgba[i * 4 + 2] = 255;
		rgba[i * 4 + 3] = alpha[i];
	}

	D3D11_TEXTURE2D_DESC textureDesc{};
	textureDesc.Width = static_cast<UINT>(textureWidth);
	textureDesc.Height = static_cast<UINT>(textureHeight);
	textureDesc.MipLevels = 1;
	textureDesc.ArraySize = 1;
	textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	textureDesc.SampleDesc.Count = 1;
	textureDesc.Usage = D3D11_USAGE_IMMUTABLE;
	textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

	D3D11_SUBRESOURCE_DATA initialData{};
	initialData.pSysMem = rgba.data();
	initialData.SysMemPitch = static_cast<UINT>(textureWidth * 4);

	ID3D11Texture2D* texture = nullptr;
	if (FAILED(Renderer::GetDevice()->CreateTexture2D(&textureDesc, &initialData, &texture))) return false;
	const HRESULT result = Renderer::GetDevice()->CreateShaderResourceView(texture, nullptr, &texture_);
	texture->Release();
	if (FAILED(result)) return false;

	renderedWidth_ = static_cast<float>(textureWidth);
	renderedHeight_ = static_cast<float>(textureHeight);
	return true;
}

float TextRenderer::GetTextWidth()
{
	RebuildTexture();
	return renderedWidth_;
}

float TextRenderer::GetTextHeight()
{
	RebuildTexture();
	return renderedHeight_;
}

void TextRenderer::UpdateVertexBuffer(float x, float y)
{
	D3D11_MAPPED_SUBRESOURCE mapped{};
	if (FAILED(Renderer::GetDeviceContext()->Map(vertexBuffer_, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
	auto* vertices = static_cast<VERTEX_3D*>(mapped.pData);
	vertices[0] = { XMFLOAT3(x, y, 0.0f), {}, color_, XMFLOAT2(0.0f, 0.0f) };
	vertices[1] = { XMFLOAT3(x + renderedWidth_, y, 0.0f), {}, color_, XMFLOAT2(1.0f, 0.0f) };
	vertices[2] = { XMFLOAT3(x, y + renderedHeight_, 0.0f), {}, color_, XMFLOAT2(0.0f, 1.0f) };
	vertices[3] = { XMFLOAT3(x + renderedWidth_, y + renderedHeight_, 0.0f), {}, color_, XMFLOAT2(1.0f, 1.0f) };
	Renderer::GetDeviceContext()->Unmap(vertexBuffer_, 0);
}

void TextRenderer::DrawAt(float x, float y)
{
	if (!RebuildTexture() || vertexBuffer_ == nullptr) return;
	UpdateVertexBuffer(x, y);
	Renderer::SetWorldViewProjection2D();
	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &vertexBuffer_, &stride, &offset);
	Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &texture_);
	Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
	Renderer::SetMaterial(material_);
	Renderer::GetDeviceContext()->Draw(4, 0);
}

void TextRenderer::Uninit()
{
	SAFE_RELEASE(texture_);
	SAFE_RELEASE(vertexBuffer_);
	delete fontData_;
	fontData_ = nullptr;
}
