# Image Enhancer - Face Photo Enhancement Tool

hey! this is a simple image enhancer program i made for improving face photos. it removes blur, adjusts colors, and makes photos look better automatically.

## What it does

the program does these things automaticaly:
- fixes white balance so colors look natural
- removes noise from the image
- **deblurs the image** (main feature - removes blur using wiener filter)
- sharpens details at multiple scales
- adjusts saturation if needed
- makes face photos look clearer and sharper

## How to compile

first make sure you have the stb image libraries (they should already be in the folder). then just compile:

```bash
g++ -std=c++17 -O3 -o enhancer main.cpp image.cpp filters.cpp
```

thats it! if you get any errors make sure you have a C++17 compiler.

## How to use

super simple - just give input image and output image name:

```bash
./enhancer input.jpg output.jpg
```

### Examples

```bash
# enhance a face photo (most common use)
./enhancer face-9-DSC_6029.JPG face9_enhanced.jpg

# works with png too
./enhancer my-photo.png enhanced-photo.png

# the program uses best settings by default so you dont need to change anything
```

## Want to adjust settings?

normally you dont need to but if you want more control:

```bash
# change deblur strength (sigma=blur size, K=smoothness, iters=quality, step=speed)
./enhancer input.jpg output.jpg --deblur-wiener 1.2 0.01 40 0.02

# adjust saturation (1.0=normal, >1.0=more colorful, <1.0=less colorful)
./enhancer input.jpg output.jpg --saturation 1.2

# make image bigger before processing
./enhancer input.jpg output.jpg --upscale 1.5

# adjust brightness and contrast if needed
./enhancer input.jpg output.jpg --brightness 10 --contrast 5
```

## What files do you need

- `main.cpp` - main program file
- `filters.cpp` - all the image processing functions
- `filters.h` - header for filters
- `image.cpp` - image loading/saving code
- `image.h` - header for image structure
- `stb_image.h` - library for reading images
- `stb_image_write.h` - library for writing images

## Tips

- works best on face photos and portraits
- automatically detects if output should be jpg or png based on file extension
- for very blurry images, the deblur might take few seconds (its doing alot of calculations)
- if result is too sharp or has artifacts, reduce the deblur sigma value
- default settings work good for most photos so just try it!

## Technical stuff (if you care)

the deblurring uses:
- wiener filter with gradient descent optimization
- edge tapering to reduce ringing
- adaptive step size with backtracking
- laplacian ringing suppression
- processes only luminance channel to avoid color artifacts

but honestly you dont need to understand all that - it just works :)

## Common problems

**"command not found"** - make sure you compiled it first and youre in the right folder

**"failed to load image"** - check the image path is correct and file exists

**image looks wierd after enhancement** - try with default settings first, some images might need different parameters

**takes too long** - for big images it might take 10-20 seconds, thats normal. you can reduce iterations if needed.

## Results - Before and After

here are some example results showing original vs enhanced images:

### Image 1
<table>
<tr>
<td><img src="img1.JPG" width="400"/><br/><b>Original</b></td>
<td><img src="result_img1.jpg" width="400"/><br/><b>Enhanced</b></td>
</tr>
</table>

### Image 2
<table>
<tr>
<td><img src="img2.JPG" width="400"/><br/><b>Original</b></td>
<td><img src="result_img2.jpg" width="400"/><br/><b>Enhanced</b></td>
</tr>
</table>

### Image 3
<table>
<tr>
<td><img src="img3.JPG" width="400"/><br/><b>Original</b></td>
<td><img src="result_img3.jpg" width="400"/><br/><b>Enhanced</b></td>
</tr>
</table>

### Image 4
<table>
<tr>
<td><img src="img4.JPG" width="400"/><br/><b>Original</b></td>
<td><img src="result_img4.jpg" width="400"/><br/><b>Enhanced</b></td>
</tr>
</table>

as you can see the enhanced images have better sharpness, more natural colors, and reduced blur!

---

## Made by

image enhancer for face photo enhancement
uses c++ with stb_image library (no opencv needed!)

feel free to modify and improve it!
