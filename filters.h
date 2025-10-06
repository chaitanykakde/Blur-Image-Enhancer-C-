// header file for all filter functions
// declares all the image processing stuff
#pragma once

#include "image.h"

// adjust brightnes and contrast without messing up colors
// works in YCbCr space so hue stays same
void adjustBrightnessContrastLuma(Image& img, int brightness, int contrast);

// median filter that preserves edges
// doesnt blur sharp details like eyes
void medianFilter3x3EdgeAware(Image& img, float tl, float th);

// sharpen only brightness channel to avoid weird color halos
void unsharpMaskLuma(Image& img, float sigma, float amount);

// main deblur function - wiener filter
// removes blur using gradient decent optimization
void wienerDeblurLuma(Image& img, float sigma, float K, int iterations, float stepSize);

// make colors more or less saturated
void boostSaturation(Image& img, float saturationScale);

// fix white balance so colors look natural
void grayWorldWhiteBalance(Image& img);

// upscale image using bicubic interpolation (smooth)
void upscaleBicubic(Image& img, float scale);

// sharpen at multiple scales - works better than basic sharpen
void multiscaleSharpen(Image& img, float amount, int levels);


