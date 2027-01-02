/*
 * FrameCheck — test helper: capture the frame buffer with
 * BScreen::GetBitmap() and report simple statistics (non-black
 * pixel ratio, average colour). Used as a landmark check for what
 * is actually on screen during a saver run — e.g. to prove the
 * countdown is drawn over the captured desktop rather than over
 * black (non-black ratio far above the numerals-only case).
 *
 *   FrameCheck
 *
 * Not part of the deliverable.
 */


#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <Application.h>
#include <Bitmap.h>
#include <Screen.h>


int
main(int argc, char** argv)
{
	BApplication app("application/x-vnd.BrightnessSaver-framecheck");

	BScreen screen;
	if (!screen.IsValid()) {
		printf("screen invalid\n");
		return 1;
	}

	BBitmap* bitmap = NULL;
	status_t status = screen.GetBitmap(&bitmap, false);
	if (status != B_OK || bitmap == NULL) {
		printf("GetBitmap failed: %s\n", strerror(status));
		return 1;
	}

	BRect bounds = bitmap->Bounds();
	int32 width = (int32)bounds.Width() + 1;
	int32 height = (int32)bounds.Height() + 1;
	int32 bpr = bitmap->BytesPerRow();
	uint8* bits = (uint8*)bitmap->Bits();
	color_space space = bitmap->ColorSpace();

	int64 total = 0;
	int64 nonBlack = 0;
	int64 sumR = 0, sumG = 0, sumB = 0;

	// Sample every 7th pixel in both axes; plenty for statistics.
	for (int32 y = 0; y < height; y += 7) {
		uint8* row = bits + y * bpr;
		for (int32 x = 0; x < width; x += 7) {
			uint8 b = 0, g = 0, r = 0;
			if (space == B_RGB32 || space == B_RGBA32) {
				uint32 pixel = *(uint32*)(row + x * 4);
				b = pixel & 0xff;
				g = (pixel >> 8) & 0xff;
				r = (pixel >> 16) & 0xff;
			} else if (space == B_RGB16) {
				uint16 pixel = *(uint16*)(row + x * 2);
				r = (pixel >> 11) << 3;
				g = ((pixel >> 5) & 0x3f) << 2;
				b = (pixel & 0x1f) << 3;
			} else {
				printf("unsupported color space %d\n", space);
				delete bitmap;
				return 1;
			}
			total++;
			sumR += r;
			sumG += g;
			sumB += b;
			if (r > 16 || g > 16 || b > 16)
				nonBlack++;
		}
	}

	printf("frame %" B_PRId32 "x%" B_PRId32
		" nonblack %.1f%% avg rgb(%" B_PRId64 ",%" B_PRId64
		",%" B_PRId64 ")\n",
		width, height,
		total > 0 ? 100.0 * nonBlack / total : 0.0,
		total > 0 ? sumR / total : 0,
		total > 0 ? sumG / total : 0,
		total > 0 ? sumB / total : 0);

	delete bitmap;
	return 0;
}
