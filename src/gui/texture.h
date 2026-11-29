#pragma once

namespace gui::texture {
	struct Image {
		ID3D11ShaderResourceView* srv = nullptr;
		int width = 0;
		int height = 0;

		void release();
		[[nodiscard]] bool valid() const {
			return srv != nullptr;
		}
	};

	// Lädt jpg/png/bmp/... per WIC in eine D3D11-Textur. Nur im GUI-Thread aufrufen.
	bool load_from_file(const std::filesystem::path& path, Image& out);
}
