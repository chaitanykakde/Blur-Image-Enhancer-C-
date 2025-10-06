// all the image filter functions
// includes deblur, sharpen, denoise etc
#include <algorithm>
#include <cmath>
#include <vector>

#include "filters.h"

// make sure value is between 0-255 for byte
static inline unsigned char clampToByte(int v) {
	if (v < 0) return 0;
	if (v > 255) return 255;
	return (unsigned char)v;
}

// same as above but for float values
static inline unsigned char clampToByteF(float v) {
	if (v < 0.0f) return 0;
	if (v > 255.0f) return 255;
	return (unsigned char)(v + 0.5f);
}

// declare helper functions so we can use them anywhere
// YCbCr is better than RGB for brightness adjustments
static inline void rgbToYCbCr(unsigned char r, unsigned char g, unsigned char b,
    float& Y, float& Cb, float& Cr);
static inline void yCbCrToRgb(float Y, float Cb, float Cr,
    unsigned char& r, unsigned char& g, unsigned char& b);

// Forward declarations for helpers used later
static void convolveSeparableFloatRGB(const Image& src, std::vector<float>& out, const std::vector<float>& k);
static void rgbToHsv(unsigned char r, unsigned char g, unsigned char b,
    float& h, float& s, float& v);

// adjust brightness and contrast in luma space
// this way colors dont get messed up
void adjustBrightnessContrastLuma(Image& img, int brightness, int contrast) {
    if (img.channels < 3) return;
    float b = (float)brightness;
    float c = (float)contrast / 100.0f;
    float contrastScale = std::tan((c + 1.0f) * 3.14159265f / 4.0f); // using tan for contrast curve
    for (int y = 0; y < img.height; ++y) {
        unsigned char* row = img.data.data() + (size_t)y * img.stride;
        for (int x = 0; x < img.width; ++x) {
            unsigned char r = row[x * img.channels + 0];
            unsigned char g = row[x * img.channels + 1];
            unsigned char bch = row[x * img.channels + 2];
            float Y, Cb, Cr;
            rgbToYCbCr(r, g, bch, Y, Cb, Cr);
            float Yn = (Y - 128.0f) * contrastScale + 128.0f + b;
            unsigned char rr, gg, bb;
            yCbCrToRgb(std::clamp(Yn, 0.0f, 255.0f), Cb, Cr, rr, gg, bb);
            row[x * img.channels + 0] = rr;
            row[x * img.channels + 1] = gg;
            row[x * img.channels + 2] = bb;
        }
    }
}

// convert between RGB and YCbCr color spaces
// BT.601 standard for SD video
static inline void rgbToYCbCr(unsigned char r, unsigned char g, unsigned char b,
	float& Y, float& Cb, float& Cr) {
	Y  =  0.299f * r + 0.587f * g + 0.114f * b;
	Cb = -0.168736f * r - 0.331264f * g + 0.5f * b + 128.0f;
	Cr =  0.5f * r - 0.418688f * g - 0.081312f * b + 128.0f;
}

static inline void yCbCrToRgb(float Y, float Cb, float Cr,
	unsigned char& r, unsigned char& g, unsigned char& b) {
	float cb = Cb - 128.0f;
	float cr = Cr - 128.0f;
	float rf = Y + 1.402f * cr;
	float gf = Y - 0.344136f * cb - 0.714136f * cr;
	float bf = Y + 1.772f * cb;
	r = clampToByteF(rf);
	g = clampToByteF(gf);
	b = clampToByteF(bf);
}

// median filter helpers
// finds middle value from 9 pixels (3x3 window)
static unsigned char medianOf9(unsigned char window[9]) {
	// simple sort for small array
	for (int i = 1; i < 9; ++i) {
		unsigned char key = window[i];
		int j = i - 1;
		while (j >= 0 && window[j] > key) { window[j + 1] = window[j]; --j; }
		window[j + 1] = key;
	}
	return window[4]; // middle value after sorting
}

// basic median filter - good for removing noise
void medianFilter3x3(Image& img) {
	if (img.channels < 3) return;
	std::vector<unsigned char> out(img.data.size());
	for (int y = 0; y < img.height; ++y) {
		for (int x = 0; x < img.width; ++x) {
			for (int ch = 0; ch < 3; ++ch) {
				unsigned char w9[9];
				int k = 0;
				for (int dy = -1; dy <= 1; ++dy) {
					int yy = std::clamp(y + dy, 0, img.height - 1);
					for (int dx = -1; dx <= 1; ++dx) {
						int xx = std::clamp(x + dx, 0, img.width - 1);
						w9[k++] = img.data[(size_t)yy * img.stride + xx * img.channels + ch];
					}
				}
				unsigned char m = medianOf9(w9);
				out[(size_t)y * img.stride + x * img.channels + ch] = m;
			}
			// keep alpha channel unchanged
			for (int ch = 3; ch < img.channels; ++ch) {
				out[(size_t)y * img.stride + x * img.channels + ch] =
					img.data[(size_t)y * img.stride + x * img.channels + ch];
			}
		}
	}
	img.data.swap(out);
}

// edge aware median filter - dont blur edges!
// this preserves sharp details like eyes
void medianFilter3x3EdgeAware(Image& img, float tl, float th) {
    if (img.channels < 3) return;
    // first calculate how strong edges are using sobel operator
    std::vector<float> lum((size_t)img.width * img.height, 0.0f);
    for (int y = 0; y < img.height; ++y) {
        const unsigned char* row = img.data.data() + (size_t)y * img.stride;
        for (int x = 0; x < img.width; ++x) {
            float Y, Cb, Cr;
            rgbToYCbCr(row[x * img.channels + 0], row[x * img.channels + 1], row[x * img.channels + 2], Y, Cb, Cr);
            lum[(size_t)y * img.width + x] = Y;
        }
    }
    auto lumAt = [&](int yy, int xx) -> float {
        yy = std::clamp(yy, 0, img.height - 1);
        xx = std::clamp(xx, 0, img.width - 1);
        return lum[(size_t)yy * img.width + xx];
    };
    std::vector<float> grad((size_t)img.width * img.height, 0.0f);
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            float gx = -lumAt(y-1,x-1) - 2*lumAt(y, x-1) - lumAt(y+1, x-1)
                       +lumAt(y-1,x+1) + 2*lumAt(y, x+1) + lumAt(y+1, x+1);
            float gy = -lumAt(y-1,x-1) - 2*lumAt(y-1,x) - lumAt(y-1,x+1)
                       +lumAt(y+1,x-1) + 2*lumAt(y+1,x) + lumAt(y+1,x+1);
            grad[(size_t)y * img.width + x] = std::sqrt(gx*gx + gy*gy); // gradient magnitue
        }
    }
    // get median filtered version
    std::vector<unsigned char> med(img.data.size());
    Image tmp = img; // make copy
    tmp.data = img.data;
    medianFilter3x3(tmp);
    med.swap(tmp.data);
    // blend based on edge strength - sharp edges keep original, smooth areas use median
    std::vector<unsigned char> out(img.data.size());
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            float g = grad[(size_t)y * img.width + x];
            float w = 0.0f; // weight for median filter
            if (g <= tl) w = 1.0f; else if (g >= th) w = 0.0f; else w = 1.0f - (g - tl) / (th - tl); // linear ramp
            for (int ch = 0; ch < 3; ++ch) {
                size_t idx = (size_t)y * img.stride + x * img.channels + ch;
                float v = w * med[idx] + (1.0f - w) * img.data[idx];
                out[idx] = clampToByteF(v);
            }
            for (int ch = 3; ch < img.channels; ++ch) {
                size_t idx = (size_t)y * img.stride + x * img.channels + ch;
                out[idx] = img.data[idx];
            }
        }
    }
    img.data.swap(out);
}

// create gaussian blur kernel for smoothing
// separable means we can do horizontal then vertical (faster)
static std::vector<float> gaussianKernel1D(float sigma) {
	int radius = std::max(1, (int)std::ceil(3.0f * sigma)); // 3*sigma covers most of bell curve
	int size = 2 * radius + 1;
	std::vector<float> k(size);
	float sum = 0.0f;
	float inv2s2 = 1.0f / (2.0f * sigma * sigma);
	for (int i = -radius; i <= radius; ++i) {
		float v = std::exp(-(i * i) * inv2s2);
		k[i + radius] = v;
		sum += v;
	}
	for (int i = 0; i < size; ++i) k[i] /= sum; // normalize so sum = 1
	return k;
}
// apply gaussian blur to single channel float image
// does horizontal pass then vertical pass
static void gaussianBlurFloat1C(const std::vector<float>& src, int w, int h, std::vector<float>& dst, float sigma) {
    std::vector<float> k = gaussianKernel1D(sigma);
    int radius = (int)k.size() / 2;
    std::vector<float> tmp((size_t)w*h, 0.0f);
    dst.assign((size_t)w*h, 0.0f);
    // blur horizontaly first
    for (int y=0;y<h;++y){
        for (int x=0;x<w;++x){
            float acc=0.0f; for(int i=-radius;i<=radius;++i){int xx=std::clamp(x+i,0,w-1); acc += k[i+radius]*src[(size_t)y*w+xx];}
            tmp[(size_t)y*w+x]=acc;
        }
    }
    // then blur verticaly
    for (int y=0;y<h;++y){
        for (int x=0;x<w;++x){
            float acc=0.0f; for(int i=-radius;i<=radius;++i){int yy=std::clamp(y+i,0,h-1); acc += k[i+radius]*tmp[(size_t)yy*w+x];}
            dst[(size_t)y*w+x]=acc;
        }
    }
}

// old deblur method - richardson lucy
// not using now, wiener works better
#if 0
void richardsonLucyLuma(Image& img, float sigma, int iterations, float damping) {
    if (img.channels < 3) return;
    iterations = std::clamp(iterations, 1, 30);
    damping = std::clamp(damping, 0.1f, 1.0f);
    // Extract Y
    std::vector<float> Y((size_t)img.width*img.height);
    std::vector<float> Cb((size_t)img.width*img.height);
    std::vector<float> Cr((size_t)img.width*img.height);
    for (int y=0;y<img.height;++y){
        unsigned char* row = img.data.data() + (size_t)y*img.stride;
        for (int x=0;x<img.width;++x){
            float Yv,Cbv,Crv; rgbToYCbCr(row[x*img.channels+0],row[x*img.channels+1],row[x*img.channels+2],Yv,Cbv,Crv);
            Y[(size_t)y*img.width+x]=Yv; Cb[(size_t)y*img.width+x]=Cbv; Cr[(size_t)y*img.width+x]=Crv;
        }
    }
    // PSF is Gaussian; RL needs forward blur and normalization
    std::vector<float> est = Y; // initial estimate = observed
    std::vector<float> blurred, ratio, corr;
    ratio.resize(est.size()); corr.resize(est.size());
    for (int it=0; it<iterations; ++it) {
        gaussianBlurFloat1C(est, img.width, img.height, blurred, sigma);
        for (size_t i=0;i<ratio.size();++i){ float b = std::max(1e-6f, blurred[i]); ratio[i] = Y[i] / b; }
        // Backproject (blur ratio) and update
        gaussianBlurFloat1C(ratio, img.width, img.height, corr, sigma);
        for (size_t i=0;i<est.size();++i){ est[i] = std::clamp(est[i] * (damping * corr[i] + (1.0f - damping)), 0.0f, 255.0f); }
    }
    // Recompose with original chroma
    for (int y=0;y<img.height;++y){
        unsigned char* row = img.data.data() + (size_t)y*img.stride;
        for (int x=0;x<img.width;++x){
            unsigned char r,g,b; yCbCrToRgb(est[(size_t)y*img.width+x], Cb[(size_t)y*img.width+x], Cr[(size_t)y*img.width+x], r,g,b);
            row[x*img.channels+0]=r; row[x*img.channels+1]=g; row[x*img.channels+2]=b;
        }
    }
}
#endif

// histogram equalization code
// tried it but results were not good so disabled
#if 0
static void equalizeTile(const std::vector<unsigned char>& Y, int w, int h, int x0, int y0, int tw, int th, float clipLimit, std::vector<unsigned char>& out) {
    int x1 = std::min(w, x0 + tw), y1 = std::min(h, y0 + th);
    int hist[256] = {0};
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) hist[Y[(size_t)y*w + x]]++;
    }
    int tileArea = (x1 - x0) * (y1 - y0);
    int clip = (int)std::round(clipLimit * tileArea);
    if (clip > 0) {
        int excess = 0;
        for (int i = 0; i < 256; ++i) { if (hist[i] > clip) { excess += hist[i] - clip; hist[i] = clip; } }
        int redist = excess / 256; int rem = excess % 256;
        for (int i = 0; i < 256; ++i) hist[i] += redist;
        for (int i = 0; i < rem; ++i) hist[i]++;
    }
    int cdf[256]; int acc = 0; for (int i = 0; i < 256; ++i) { acc += hist[i]; cdf[i] = acc; }
    float scale = 255.0f / std::max(1, cdf[255]);
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            out[(size_t)y*w + x] = (unsigned char)std::clamp((int)std::round(cdf[Y[(size_t)y*w + x]] * scale), 0, 255);
        }
    }
}

void claheLuma(Image& img, int tilesX, int tilesY, float clipLimit) {
    if (img.channels < 3) return;
    tilesX = std::max(1, tilesX); tilesY = std::max(1, tilesY);
    clipLimit = std::clamp(clipLimit, 0.0f, 1.0f);
    int w = img.width, h = img.height;
    std::vector<unsigned char> Y8((size_t)w*h);
    for (int y=0;y<h;++y){
        unsigned char* row = img.data.data() + (size_t)y*img.stride;
        for (int x=0;x<w;++x){ float Y,Cb,Cr; rgbToYCbCr(row[x*img.channels+0],row[x*img.channels+1],row[x*img.channels+2],Y,Cb,Cr); Y8[(size_t)y*w+x]=(unsigned char)std::clamp((int)std::round(Y),0,255); }
    }
    std::vector<unsigned char> Yeq = Y8;
    int tw = (w + tilesX - 1) / tilesX;
    int th = (h + tilesY - 1) / tilesY;
    for (int ty=0; ty<h; ty+=th) {
        for (int tx=0; tx<w; tx+=tw) {
            equalizeTile(Y8, w, h, tx, ty, tw, th, clipLimit, Yeq);
        }
    }
    // Write back
    for (int y=0;y<h;++y){
        unsigned char* row = img.data.data() + (size_t)y*img.stride;
        for (int x=0;x<w;++x){ float Y,Cb,Cr; rgbToYCbCr(row[x*img.channels+0],row[x*img.channels+1],row[x*img.channels+2],Y,Cb,Cr);
            unsigned char r,g,b; yCbCrToRgb((float)Yeq[(size_t)y*w+x], Cb, Cr, r,g,b); row[x*img.channels+0]=r; row[x*img.channels+1]=g; row[x*img.channels+2]=b; }
    }
}
#endif

// multiscale sharpening - sharpen at different scales
// this gives better results than single scale
void multiscaleSharpen(Image& img, float amount, int levels) {
    if (img.channels < 3) return; levels = std::clamp(levels, 1, 4);
    // build pyramid of blurred images
    int w=img.width, h=img.height;
    std::vector<std::vector<float>> pyr;
    std::vector<float> base((size_t)w*h*3);
    for(int y=0;y<h;++y){ for(int x=0;x<w;++x){ for(int c=0;c<3;++c){ base[((size_t)y*w+x)*3+c]=img.data[(size_t)y*img.stride + x*img.channels + c]; } } }
    pyr.push_back(base);
    std::vector<float> cur = base;
    for(int l=1;l<=levels;++l){
        std::vector<float> blurred((size_t)w*h*3);
        // blur each color channel seperately
        for (int c=0;c<3;++c){
            // get one channel
            std::vector<float> ch((size_t)w*h);
            for(int y=0;y<h;++y){ for(int x=0;x<w;++x){ ch[(size_t)y*w+x]=cur[((size_t)y*w+x)*3+c]; } }
            std::vector<float> chb; gaussianBlurFloat1C(ch, w, h, chb, 1.0f + 0.6f*(l-1));
            for(int y=0;y<h;++y){ for(int x=0;x<w;++x){ blurred[((size_t)y*w+x)*3+c]=chb[(size_t)y*w+x]; } }
        }
        pyr.push_back(blurred); cur.swap(blurred);
    }
    // add back details from each scale
    std::vector<float> out = base;
    for(int l=1;l<=levels;++l){
        const std::vector<float>& coarser = pyr[l]; // more blurred
        const std::vector<float>& finer = pyr[l-1]; // less blurred
        float wgt = amount / (float)levels; // weight for this level
        for(size_t i=0;i<out.size();++i){ float detail = finer[i] - coarser[i]; out[i] = std::clamp(out[i] + wgt*detail, 0.0f, 255.0f); } // add weighted detail
    }
    // copy back to image
    for(int y=0;y<h;++y){ for(int x=0;x<w;++x){ for(int c=0;c<3;++c){ img.data[(size_t)y*img.stride + x*img.channels + c] = clampToByteF(out[((size_t)y*w+x)*3+c]); } } }
}


// main deblur function - wiener filter with gradient descent
// this is the most important function for removing blur!
void wienerDeblurLuma(Image& img, float sigma, float K, int iterations, float stepSize) {
    if (img.channels < 3) return;
    iterations = std::clamp(iterations, 1, 100);
    K = std::max(1e-6f, K);
    stepSize = std::clamp(stepSize, 0.001f, 1.0f);
    int w = img.width, h = img.height;
    // seperate luma from chroma so we only deblur brightness
    std::vector<float> Y((size_t)w*h), Cb((size_t)w*h), Cr((size_t)w*h);
    for (int y=0;y<h;++y){ unsigned char* row = img.data.data() + (size_t)y*img.stride; for(int x=0;x<w;++x){ float yv,cb,cr; rgbToYCbCr(row[x*img.channels+0],row[x*img.channels+1],row[x*img.channels+2], yv,cb,cr); Y[(size_t)y*w+x]=yv; Cb[(size_t)y*w+x]=cb; Cr[(size_t)y*w+x]=cr; } }

    // reduce ringing artifacts at image borders by tapering edges
    {
        std::vector<float> Yb; gaussianBlurFloat1C(Y, w, h, Yb, std::max(0.5f, sigma*0.75f));
        const float alpha = 0.2f; // blend 20% with blurred
        for (size_t i=0;i<Y.size();++i) Y[i] = (1.0f - alpha)*Y[i] + alpha*Yb[i];
    }

    // solve wiener deconvolution using gradient descent
    // tries to minimize error while keeping result smooth (K controls smoothnes)
    std::vector<float> xEst = Y; // start with blurry image as initial guess
    std::vector<float> Hx, grad, HtHx, resid, xPrev;
    // function to calculate how good our deblur is (lower is better)
    auto computeLoss = [&](const std::vector<float>& x)->double{
        std::vector<float> HxL; gaussianBlurFloat1C(x, w, h, HxL, sigma);
        double mseData = 0.0, mseReg = 0.0; size_t N = x.size();
        for (size_t i=0;i<N;++i){ double d = (double)HxL[i] - (double)Y[i]; mseData += d*d; double xr = (double)x[i]; mseReg += xr*xr; } // calculate errors
        return (mseData / (double)N) + (double)K * (mseReg / (double)N);
    };

    double prevLoss = computeLoss(xEst);
    const double tol = 1e-4; // stop if improvement too small
    const float stepMin = 1e-4f;

    // iterativly improve the deblured image
    for (int it=0; it<iterations; ++it) {
        gaussianBlurFloat1C(xEst, w, h, Hx, sigma); // simulate blur
        // calculate how far we are from target
        resid.resize(Hx.size()); for (size_t i=0;i<Hx.size();++i) resid[i] = Hx[i] - Y[i];
        // compute gradient (direction to improve)
        gaussianBlurFloat1C(resid, w, h, HtHx, sigma); // blur the residual
        grad.resize(xEst.size()); for (size_t i=0;i<xEst.size();++i) grad[i] = 2.0f * (HtHx[i] + K * xEst[i]);

        // take a step in gradient direction, but backtrack if it makes things worse
        xPrev = xEst; // save current state
        for (size_t i=0;i<xEst.size();++i) xEst[i] = std::clamp(xEst[i] - stepSize * grad[i], 0.0f, 255.0f);
        double loss = computeLoss(xEst);
        int bt = 0;
        while (loss > prevLoss && stepSize > stepMin && bt < 8) { // if loss got worse, reduce step size
            stepSize *= 0.5f; // try smaller step
            xEst = xPrev; // go back
            for (size_t i=0;i<xEst.size();++i) xEst[i] = std::clamp(xEst[i] - stepSize * grad[i], 0.0f, 255.0f);
            loss = computeLoss(xEst);
            ++bt;
        }

        double relImprovement = (prevLoss - loss) / std::max(1e-12, prevLoss);
        prevLoss = loss;
        if (relImprovement < tol) break; // stop if not improving much
    }

    // remove ringing artifacts using laplacian filter
    // this helps reduce halos around edges
    {
        std::vector<float> lap((size_t)w*h, 0.0f);
        auto at = [&](int yy,int xx)->float{ yy=std::clamp(yy,0,h-1); xx=std::clamp(xx,0,w-1); return xEst[(size_t)yy*w+xx]; };
        for (int y=0;y<h;++y){ for (int x=0;x<w;++x){
            float c = at(y,x); float l = -4*c + at(y-1,x) + at(y+1,x) + at(y,x-1) + at(y,x+1); // laplacian operator
            lap[(size_t)y*w+x] = l;
        }}
        const float thr = 0.6f; // threshold for ringing detection
        for (size_t i=0;i<lap.size();++i){ float l = lap[i]; float s = (l>thr)?(l-thr):((l<-thr)?(l+thr):0.0f); xEst[i] += 0.1f * (-s); } // soft threshold
        for (size_t i=0;i<xEst.size();++i) xEst[i] = std::clamp(xEst[i], 0.0f, 255.0f);
    }

    // put luma back with original chroma to get RGB
    for (int y=0;y<h;++y){ unsigned char* row = img.data.data() + (size_t)y*img.stride; for(int xi=0;xi<w;++xi){ unsigned char r,g,b; yCbCrToRgb(xEst[(size_t)y*w+xi], Cb[(size_t)y*w+xi], Cr[(size_t)y*w+xi], r,g,b); row[xi*img.channels+0]=r; row[xi*img.channels+1]=g; row[xi*img.channels+2]=b; } }
}

// convolution helper for RGB images
// uses float precision to avoid rounding errors
static void convolveSeparableFloatRGB(const Image& src, std::vector<float>& out, const std::vector<float>& k) {
    int radius = (int)k.size() / 2;
    out.assign((size_t)src.width * src.height * 3, 0.0f);
    std::vector<float> tmp(out.size(), 0.0f);

    // convolve horizontaly
    for (int y = 0; y < src.height; ++y) {
        for (int x = 0; x < src.width; ++x) {
            for (int ch = 0; ch < 3; ++ch) {
                float acc = 0.0f;
                for (int i = -radius; i <= radius; ++i) {
                    int xx = std::clamp(x + i, 0, src.width - 1);
                    acc += k[i + radius] * (float)src.data[(size_t)y * src.stride + xx * src.channels + ch];
                }
                tmp[((size_t)y * src.width + x) * 3 + ch] = acc;
            }
        }
    }
    // then convolve verticaly
    for (int y = 0; y < src.height; ++y) {
        for (int x = 0; x < src.width; ++x) {
            for (int ch = 0; ch < 3; ++ch) {
                float acc = 0.0f;
                for (int i = -radius; i <= radius; ++i) {
                    int yy = std::clamp(y + i, 0, src.height - 1);
                    acc += k[i + radius] * tmp[((size_t)yy * src.width + x) * 3 + ch];
                }
                out[((size_t)y * src.width + x) * 3 + ch] = acc;
            }
        }
    }
}

// unsharp mask - classic sharpening method
// subtracts blurred version from original
void unsharpMask(Image& img, float sigma, float amount) {
	if (img.channels < 3) return;
	if (sigma <= 0.0f || amount <= 0.0f) return;
    std::vector<float> k = gaussianKernel1D(sigma);
    std::vector<float> blurred; // blur the image
    convolveSeparableFloatRGB(img, blurred, k);

    const float threshold = 2.0f; // dont sharpen tiny noise
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            for (int ch = 0; ch < 3; ++ch) {
                int idxB = ((int)((size_t)y * img.width + x) * 3 + ch);
                int idx = (int)((size_t)y * img.stride + x * img.channels + ch);
                float srcv = (float)img.data[idx];
                float blrv = blurred[idxB];
                float detail = srcv - blrv; // get high frequency details
                if (std::fabs(detail) < threshold) detail = 0.0f; // ignore small details
                float out = srcv + amount * detail; // add back amplified details
                img.data[idx] = clampToByteF(out);
            }
            // alpha unchanged
        }
    }
}

// color space conversion helpers
// HSV is good for saturation adjustments
static void rgbToHsv(unsigned char r, unsigned char g, unsigned char b,
	float& h, float& s, float& v) {
	float rf = r / 255.0f, gf = g / 255.0f, bf = b / 255.0f;
	float maxc = std::max(rf, std::max(gf, bf));
	float minc = std::min(rf, std::min(gf, bf));
	float delta = maxc - minc;
	v = maxc;
	s = (maxc == 0.0f) ? 0.0f : (delta / maxc);
	if (delta == 0.0f) {
		h = 0.0f;
		return;
	}
	if (maxc == rf) h = 60.0f * (std::fmod(((gf - bf) / delta), 6.0f));
	else if (maxc == gf) h = 60.0f * (((bf - rf) / delta) + 2.0f);
	else h = 60.0f * (((rf - gf) / delta) + 4.0f);
	if (h < 0.0f) h += 360.0f;
}

static void hsvToRgb(float h, float s, float v,
	unsigned char& r, unsigned char& g, unsigned char& b) {
	float C = v * s;
	float hh = h / 60.0f;
	float X = C * (1.0f - std::fabs(std::fmod(hh, 2.0f) - 1.0f));
	float m = v - C;
	float rf=0, gf=0, bf=0;
	if (0.0f <= hh && hh < 1.0f) { rf = C; gf = X; bf = 0; }
	else if (1.0f <= hh && hh < 2.0f) { rf = X; gf = C; bf = 0; }
	else if (2.0f <= hh && hh < 3.0f) { rf = 0; gf = C; bf = X; }
	else if (3.0f <= hh && hh < 4.0f) { rf = 0; gf = X; bf = C; }
	else if (4.0f <= hh && hh < 5.0f) { rf = X; gf = 0; bf = C; }
	else { rf = C; gf = 0; bf = X; }
	r = clampToByteF((rf + m) * 255.0f);
	g = clampToByteF((gf + m) * 255.0f);
	b = clampToByteF((bf + m) * 255.0f);
}

// increase or decrease color saturation
void boostSaturation(Image& img, float saturationScale) {
	if (img.channels < 3) return;
	if (saturationScale == 1.0f) return;
	for (int y = 0; y < img.height; ++y) {
		unsigned char* row = img.data.data() + (size_t)y * img.stride;
		for (int x = 0; x < img.width; ++x) {
			unsigned char r = row[x * img.channels + 0];
			unsigned char g = row[x * img.channels + 1];
			unsigned char b = row[x * img.channels + 2];
			float h, s, v;
			rgbToHsv(r, g, b, h, s, v);
			s = std::clamp(s * saturationScale, 0.0f, 1.0f); // multiply saturation
			hsvToRgb(h, s, v, r, g, b); // convert back
			row[x * img.channels + 0] = r;
			row[x * img.channels + 1] = g;
			row[x * img.channels + 2] = b;
		}
	}
}

// white balance using gray world assumption
// assumes average color should be gray
void grayWorldWhiteBalance(Image& img) {
    if (img.channels < 3) return;
    double sumR = 0.0, sumG = 0.0, sumB = 0.0;
    const size_t count = (size_t)img.width * img.height;
    // calculate average color
    for (int y = 0; y < img.height; ++y) {
        const unsigned char* row = img.data.data() + (size_t)y * img.stride;
        for (int x = 0; x < img.width; ++x) {
            sumR += row[x * img.channels + 0];
            sumG += row[x * img.channels + 1];
            sumB += row[x * img.channels + 2];
        }
    }
    double avgR = sumR / (double)count;
    double avgG = sumG / (double)count;
    double avgB = sumB / (double)count;
    double gray = (avgR + avgG + avgB) / 3.0;
    // calculate how much to scale each channel to make average gray
    double scaleR = (avgR > 1e-6) ? gray / avgR : 1.0;
    double scaleG = (avgG > 1e-6) ? gray / avgG : 1.0;
    double scaleB = (avgB > 1e-6) ? gray / avgB : 1.0;
    for (int y = 0; y < img.height; ++y) {
        unsigned char* row = img.data.data() + (size_t)y * img.stride;
        for (int x = 0; x < img.width; ++x) {
            int idx = x * img.channels;
            float r = (float)(row[idx + 0] * scaleR);
            float g = (float)(row[idx + 1] * scaleG);
            float b = (float)(row[idx + 2] * scaleB);
            row[idx + 0] = clampToByteF(r);
            row[idx + 1] = clampToByteF(g);
            row[idx + 2] = clampToByteF(b);
        }
    }
}

// bicubic interpolation helpers
// catmull-rom gives smooth upscaling
static inline float cubicHermite(float A, float B, float C, float D, float t) {
    float a = -0.5f*A + 1.5f*B - 1.5f*C + 0.5f*D; // cubic polynomial coefficients
    float b = A - 2.5f*B + 2.0f*C - 0.5f*D;
    float c = -0.5f*A + 0.5f*C;
    float d = B;
    return ((a*t + b)*t + c)*t + d; // evaluate polynomial
}

// bicubic upscaling - better quality than bilinear
void upscaleBicubic(Image& img, float scale) {
    if (img.channels < 3) return;
    if (scale <= 1.0f) return;
    int nw = std::max(1, (int)std::round(img.width * scale)); // new width
    int nh = std::max(1, (int)std::round(img.height * scale)); // new height
    std::vector<unsigned char> out((size_t)nw * nh * img.channels);

    // helper to sample pixel with clamping
    auto sample = [&](int x, int y, int ch) -> float {
        x = std::clamp(x, 0, img.width - 1);
        y = std::clamp(y, 0, img.height - 1);
        return (float)img.data[(size_t)y * img.stride + x * img.channels + ch];
    };

    // for each output pixel, sample 4x4 neighborhood from input
    for (int y = 0; y < nh; ++y) {
        float gy = (y + 0.5f) / scale - 0.5f;
        int y0 = (int)std::floor(gy);
        float ty = gy - y0;
        for (int x = 0; x < nw; ++x) {
            float gx = (x + 0.5f) / scale - 0.5f;
            int x0 = (int)std::floor(gx);
            float tx = gx - x0;
            for (int ch = 0; ch < img.channels; ++ch) {
                float col[4];
                for (int m = -1; m <= 2; ++m) { // 4 rows
                    float row[4];
                    for (int n = -1; n <= 2; ++n) { // 4 columns
                        row[n + 1] = sample(x0 + n, y0 + m, ch);
                    }
                    col[m + 1] = cubicHermite(row[0], row[1], row[2], row[3], tx); // interpolate horizontaly
                }
                float val = std::clamp(cubicHermite(col[0], col[1], col[2], col[3], ty), 0.0f, 255.0f); // interpolate verticaly
                out[((size_t)y * nw + x) * img.channels + ch] = clampToByteF(val);
            }
        }
    }
    img.width = nw; img.height = nh; img.stride = nw * img.channels; img.data.swap(out);
}

// old skin detection code - not used anymore

// unsharp mask but only on luminance channel
// avoids color halos
void unsharpMaskLuma(Image& img, float sigma, float amount) {
    if (img.channels < 3) return;
    if (sigma <= 0.0f || amount <= 0.0f) return;
    // get luminance channel
    std::vector<float> Y((size_t)img.width * img.height);
    std::vector<float> Cb((size_t)img.width * img.height);
    std::vector<float> Cr((size_t)img.width * img.height);
    for (int y = 0; y < img.height; ++y) {
        unsigned char* row = img.data.data() + (size_t)y * img.stride;
        for (int x = 0; x < img.width; ++x) {
            unsigned char r = row[x * img.channels + 0];
            unsigned char g = row[x * img.channels + 1];
            unsigned char b = row[x * img.channels + 2];
            float yv, cb, cr;
            rgbToYCbCr(r, g, b, yv, cb, cr);
            Y[(size_t)y * img.width + x] = yv;
            Cb[(size_t)y * img.width + x] = cb;
            Cr[(size_t)y * img.width + x] = cr;
        }
    }
    // blur only the luminance
    std::vector<float> k = gaussianKernel1D(sigma);
    // hack: wrap Y channel as RGB image so we can reuse blur function
    Image yImg; yImg.width = img.width; yImg.height = img.height; yImg.channels = 3; yImg.stride = img.width * 3; yImg.data.assign((size_t)img.width * img.height * 3, 0);
    for (size_t i = 0; i < (size_t)img.width * img.height; ++i) {
        unsigned char v = clampToByteF(Y[i]);
        yImg.data[i * 3 + 0] = v; yImg.data[i * 3 + 1] = v; yImg.data[i * 3 + 2] = v;
    }
    std::vector<float> YbRGB;
    convolveSeparableFloatRGB(yImg, YbRGB, k);
    // compute sharpening amount per pixel
    const float threshold = 2.0f; // dont sharpen small details
    for (int y = 0; y < img.height; ++y) {
        unsigned char* row = img.data.data() + (size_t)y * img.stride;
        for (int x = 0; x < img.width; ++x) {
            float yOrig = Y[(size_t)y * img.width + x];
            float yBlur = YbRGB[((size_t)y * img.width + x) * 3 + 0];
            float detail = yOrig - yBlur; // high frequency detail
            if (std::fabs(detail) < threshold) detail = 0.0f; // skip noise
            float yNew = std::clamp(yOrig + amount * detail, 0.0f, 255.0f); // add amplified detail
            // convert back to RGB keeping original colors
            unsigned char r, g, b;
            yCbCrToRgb(yNew, Cb[(size_t)y * img.width + x], Cr[(size_t)y * img.width + x], r, g, b);
            row[x * img.channels + 0] = r;
            row[x * img.channels + 1] = g;
            row[x * img.channels + 2] = b;
        }
    }
}


