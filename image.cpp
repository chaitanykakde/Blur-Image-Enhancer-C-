// image loading and saving code
// uses stb_image library (single header library)
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <cstring>
#include <string>
#include <algorithm>

#include "image.h"

// check if filename ends with certain extension (case insensitive)
static bool hasSuffixInsensitive(const std::string& s, const std::string& suf) {
	if (s.size() < suf.size()) return false;
	for (size_t i = 0; i < suf.size(); ++i) {
		char a = (char)std::tolower(s[s.size() - suf.size() + i]);
		char b = (char)std::tolower(suf[i]);
		if (a != b) return false;
	}
	return true;
}

// load image from file (jpg, png etc)
bool loadImage(const char* path, Image& img) {
	int w, h, c;
	// load with original number of channels
	unsigned char* pixels = stbi_load(path, &w, &h, &c, 0);
	if (!pixels) return false;
	img.width = w;
	img.height = h;
	img.channels = c;
	img.stride = w * c;
	img.data.assign(pixels, pixels + (size_t)h * img.stride);
	stbi_image_free(pixels);
	return true;
}

// save image to file
bool saveImage(const char* path, const Image& img, int jpegQuality) {
	std::string p(path);
	if (hasSuffixInsensitive(p, ".png")) { // check if png
		return stbi_write_png(path, img.width, img.height, img.channels,
			img.data.data(), img.stride) != 0;
	}
	// otherwise save as jpg
	return stbi_write_jpg(path, img.width, img.height, img.channels,
		img.data.data(), jpegQuality) != 0;
}

// convert any image format to RGB (3 channels)
void convertToRGB(Image& img) {
	if (img.channels == 3) return; // already RGB
	if (img.width == 0 || img.height == 0) return;

	std::vector<unsigned char> out;
	out.resize((size_t)img.width * img.height * 3);
	// convert pixel by pixel
	for (int y = 0; y < img.height; ++y) {
		for (int x = 0; x < img.width; ++x) {
			const size_t srcIdx = (size_t)y * img.stride + (size_t)x * img.channels;
			const size_t dstIdx = ((size_t)y * img.width + x) * 3;
			unsigned char r, g, b;
			if (img.channels == 1) { // grayscale to RGB
				r = g = b = img.data[srcIdx + 0];
			} else if (img.channels == 4) { // RGBA to RGB (drop alpha)
				r = img.data[srcIdx + 0];
				g = img.data[srcIdx + 1];
				b = img.data[srcIdx + 2];
			} else { // weird channel count, do best guess
				r = img.data[srcIdx + 0];
				g = img.data[srcIdx + std::min(1, img.channels - 1)];
				b = img.data[srcIdx + std::min(2, img.channels - 1)];
			}
			out[dstIdx + 0] = r;
			out[dstIdx + 1] = g;
			out[dstIdx + 2] = b;
		}
	}
	img.channels = 3;
	img.stride = img.width * img.channels;
	img.data.swap(out);
}

// add alpha channel back to RGB image
void attachAlpha(Image& rgb, const std::vector<unsigned char>& alpha) {
	if (rgb.channels != 3) return;
	if ((int)alpha.size() != rgb.width * rgb.height) return;

	std::vector<unsigned char> out;
	out.resize((size_t)rgb.width * rgb.height * 4);
	for (int y = 0; y < rgb.height; ++y) {
		for (int x = 0; x < rgb.width; ++x) {
			const size_t i3 = ((size_t)y * rgb.width + x) * 3;
			const size_t i4 = ((size_t)y * rgb.width + x) * 4;
			out[i4 + 0] = rgb.data[i3 + 0];
			out[i4 + 1] = rgb.data[i3 + 1];
			out[i4 + 2] = rgb.data[i3 + 2];
			out[i4 + 3] = alpha[(size_t)y * rgb.width + x];
		}
	}
	rgb.channels = 4;
	rgb.stride = rgb.width * 4;
	rgb.data.swap(out);
}


