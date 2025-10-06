// main file for image enhancer program
// this handles all the comandline args and calls filters
#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>

#include "image.h"
#include "filters.h"

// print how to use the program
static void printUsage() {
	std::cout << "Usage: ./enhancer <input.(jpg|jpeg|png)> <output.(jpg|jpeg|png)> [options]\n";
	std::cout << "Options:\n";
	std::cout << "  --denoise            edge-aware denoise\n";
	std::cout << "  --upscale <float>    bicubic scale (>1.0), e.g., 1.5 or 2.0\n";
	std::cout << "  --saturation <float> set global saturation (default 1.0)\n";
	std::cout << "  --sharpen <float>    unsharp mask amount (default 0.0)\n";
	std::cout << "  --msharp <amount> <levels>  multi-scale sharpening (default 0.8 3)\n";
	std::cout << "  --deblur-wiener <sigma> <K> <iters> <step>  luma Wiener deblur (default 1.2 0.02 40 0.02)\n";
	std::cout << "  --brightness <int>   optional luma lift [-100,100] (default 0)\n";
	std::cout << "  --contrast <int>     optional luma contrast [-100,100] (default 0)\n";
}

int main(int argc, char** argv) {
	if (argc < 3) {
		printUsage();
		return 1;
	}

	std::string inputPath = argv[1];
	std::string outputPath = argv[2];

	// default values for all the paramters - these works good for face images
	int brightness = 0;      // no brightness change by defualt
	int contrast = 0;        // neutral contarst 
	bool applyDenoise = true; // denoise is on by default, helps alot
    bool applyEqualize = false; // not using this anymore, kept for backup
    float sharpenAmount = 0.0f;  // no basic sharpen, using multiscale instead
    float saturation = 1.0f;     // dont change colors by default
    float hairDark = 0.0f;       // old code, not using now
	float upscaleScale = 1.0f;   // if >1 then upscale the img
    // removed skin smoothing stuff, was not working good
// deblur settings - RL is old method, wiener is new one
    bool useRL = false; float rlSigma = 1.2f; int rlIters = 8; float rlDamp = 0.9f;
    bool useCLAHE = false; int claheTX=0, claheTY=0; float claheClip=0.0f; // histogram equaliztion
    bool useMSharp = true; float msharpAmount=0.4f; int msharpLevels=2; // multi scale sharpning (reduced from 0.8 and 3)
    bool useWiener = true; float wienerSigma=1.5f, wienerK=0.03f, wienerStep=0.015f; int wienerIters=25; // wiener deblur params (gentler settings)
    
	bool useFSharp = false; float fsharpAmount = 0.0f;

	// parse comandline arguments
	for (int i = 3; i < argc; ++i) {
		std::string arg = argv[i];
		if (arg == "--brightness" && i + 1 < argc) {
			brightness = std::atoi(argv[++i]);
		} else if (arg == "--contrast" && i + 1 < argc) {
			contrast = std::atoi(argv[++i]);
		} else if (arg == "--denoise") {
			applyDenoise = true;
        } else if (arg == "--equalize") {
            // deprecated; ignored in neutral pipeline
            applyEqualize = false;
		} else if (arg == "--sharpen" && i + 1 < argc) {
			sharpenAmount = std::atof(argv[++i]);
		} else if (arg == "--saturation" && i + 1 < argc) {
			saturation = std::atof(argv[++i]);
		} else if (arg == "--upscale" && i + 1 < argc) {
			upscaleScale = std::atof(argv[++i]);
        } else if (arg == "--msharp" && i + 2 < argc) {
			useMSharp = true; msharpAmount = std::atof(argv[++i]); msharpLevels = std::atoi(argv[++i]);
        } else if (arg == "--deblur-wiener" && i + 4 < argc) {
			useWiener = true; wienerSigma = std::atof(argv[++i]); wienerK = std::atof(argv[++i]); wienerIters = std::atoi(argv[++i]); wienerStep = std::atof(argv[++i]);
		} else {
			std::cerr << "Unknown or incomplete option: " << arg << "\n";
			printUsage();
			return 1;
		}
	}

	Image img;
	if (!loadImage(inputPath.c_str(), img)) {
		std::cerr << "Failed to load image: " << inputPath << "\n";
		return 1;
	}

	// save alpha channel seperatly if image has it (like png files)
	// we process only RGB then attach alpha back at end
	std::vector<unsigned char> alpha;
	if (img.channels == 4) {
		alpha.resize(static_cast<size_t>(img.width) * img.height);
		for (int y = 0; y < img.height; ++y) {
			for (int x = 0; x < img.width; ++x) {
				alpha[static_cast<size_t>(y) * img.width + x] =
					img.data[static_cast<size_t>(y) * img.stride + x * 4 + 3];
			}
		}
	}

	// convert grayscale or RGBA to RGB for processing
	if (img.channels == 1 || img.channels == 4) {
		convertToRGB(img);
	}

	// main image processing pipline - order matters alot!
	// first fix white balance so colors look natural
	grayWorldWhiteBalance(img);

	// upscale if user wants bigger image
	if (upscaleScale > 1.0f) {
		upscaleBicubic(img, upscaleScale);
	}

	// denoise the image but keep edges sharp
	// this helps alot for debluring later
	if (applyDenoise) {
		medianFilter3x3EdgeAware(img, 10.0f, 30.0f); // 10 and 30 are threshholds for edge detection
	}

	// adjust brightnes and contrast if user wants
	adjustBrightnessContrastLuma(img, brightness, contrast);

    // CLAHE was making images look wierd so disabled it

    // basic sharpening (optional)
    if (sharpenAmount > 0.0f) {
        unsharpMaskLuma(img, 1.1f, sharpenAmount);
    }

    // multiscale sharpning - works better than basic sharpen
    // splits image into diffrent scales and sharpens each
    if (useMSharp) {
		multiscaleSharpen(img, msharpAmount, msharpLevels);
	}

	// wiener deblur - this is the main debluring algo
	// uses gradient decent to remove blur
	if (useWiener) {
		wienerDeblurLuma(img, wienerSigma, wienerK, wienerIters, wienerStep);
	}

	// change saturation if needed
	if (saturation != 1.0f) {
		boostSaturation(img, saturation);
	}

    // removed skin detection and smoothing code

	// put back the alpha channel we saved earlier
	if (!alpha.empty()) {
		attachAlpha(img, alpha);
	}

	if (!saveImage(outputPath.c_str(), img)) {
		std::cerr << "Failed to save image: " << outputPath << "\n";
		return 1;
	}

	std::cout << "Saved enhanced image to: " << outputPath << "\n";
	return 0;
}


