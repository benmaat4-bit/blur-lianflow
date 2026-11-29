#include "texture.h"
#include "gui.h"

#include <wincodec.h>

using Microsoft::WRL::ComPtr;

void gui::texture::Image::release() {
	if (srv) {
		srv->Release();
		srv = nullptr;
	}
	width = 0;
	height = 0;
}

bool gui::texture::load_from_file(const std::filesystem::path& path, Image& out) {
	if (!d3d_device)
		return false;

	ComPtr<IWICImagingFactory> factory;
	if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
		return false;

	ComPtr<IWICBitmapDecoder> decoder;
	if (FAILED(factory->CreateDecoderFromFilename(
			path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder
		)))
		return false;

	ComPtr<IWICBitmapFrameDecode> frame;
	if (FAILED(decoder->GetFrame(0, &frame)))
		return false;

	ComPtr<IWICFormatConverter> converter;
	if (FAILED(factory->CreateFormatConverter(&converter)))
		return false;

	if (FAILED(converter->Initialize(
			frame.Get(),
			GUID_WICPixelFormat32bppRGBA,
			WICBitmapDitherTypeNone,
			nullptr,
			0.0,
			WICBitmapPaletteTypeCustom
		)))
		return false;

	UINT w = 0;
	UINT h = 0;
	if (FAILED(converter->GetSize(&w, &h)) || w == 0 || h == 0)
		return false;

	std::vector<uint8_t> pixels(static_cast<size_t>(w) * h * 4);
	if (FAILED(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(pixels.size()), pixels.data())))
		return false;

	D3D11_TEXTURE2D_DESC desc{};
	desc.Width = w;
	desc.Height = h;
	desc.MipLevels = 1;
	desc.ArraySize = 1;
	desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	desc.SampleDesc.Count = 1;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

	D3D11_SUBRESOURCE_DATA sub{};
	sub.pSysMem = pixels.data();
	sub.SysMemPitch = w * 4;

	ComPtr<ID3D11Texture2D> tex;
	if (FAILED(d3d_device->CreateTexture2D(&desc, &sub, &tex)))
		return false;

	ID3D11ShaderResourceView* new_srv = nullptr;
	if (FAILED(d3d_device->CreateShaderResourceView(tex.Get(), nullptr, &new_srv)))
		return false;

	out.release();
	out.srv = new_srv;
	out.width = static_cast<int>(w);
	out.height = static_cast<int>(h);
	return true;
}
