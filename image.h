// image data structure
// holds pixels and dimensions
#pragma once

#include <vector>

// basic image structure
// can handle grayscale, RGB, or RGBA
struct Image {
	int width = 0;
	int height = 0;
	int channels = 0;     // 1=gray, 3=RGB, 4=RGBA
	int stride = 0;       // how many bytes per row
	std::vector<unsigned char> data; // actual pixel data
};

// load and save images using stb library
bool loadImage(const char* path, Image& img);
bool saveImage(const char* path, const Image& img, int jpegQuality = 95);

// helper functions for converting between formats
void convertToRGB(Image& img);
void attachAlpha(Image& rgb, const std::vector<unsigned char>& alpha);


