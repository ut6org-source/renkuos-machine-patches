/*
 * FFrame — test helper: repeatedly capture the frame buffer from a
 * single process and print per-frame statistics:
 *
 *   t_ms nonblack% edge_nonblack% avg_r avg_g avg_b
 *
 * "edge" statistics cover only the outer 6% frame of the picture,
 * away from anything a saver draws in the centre — the decisive
 * landmark for whether a countdown is drawn over the captured
 * desktop (edges show desktop content) or over black (edges are
 * pure black). The nonblack/avg series also shows how densely a
 * CRT collapse animation actually updates the screen.
 *
 *   FFrame <interval_ms> <duration_ms>
 *
 * Not part of the deliverable.
 */


#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <Application.h>
#include <Bitmap.h>
#include <OS.h>
#include <Screen.h>


int
main(int argc, char** argv)
{
	if (argc < 3) {
		fprintf(stderr, "usage: %s <interval_ms> <duration_ms>\n",
			argv[0]);
		return 1;
	}
	int64 intervalUs = atoi(argv[1]) * 1000;
	int64 durationUs = atoi(argv[2]) * 1000;

	BApplication app("application/x-vnd.BrightnessSaver-fframe");

	BScreen screen;
	if (!screen.IsValid()) {
		printf("screen invalid\n");
		return 1;
	}

	bigtime_t start = system_time();
	bigtime_t next = start;
	while (true) {
		bigtime_t now = system_time();

		BBitmap* bitmap = NULL;
		if (screen.GetBitmap(&bitmap, false) == B_OK && bitmap != NULL) {
			BRect bounds = bitmap->Bounds();
			int32 width = (int32)bounds.Width() + 1;
			int32 height = (int32)bounds.Height() + 1;
			int32 bpr = bitmap->BytesPerRow();
			uint8* bits = (uint8*)bitmap->Bits();
			color_space space = bitmap->ColorSpace();
			int32 edgeX = width * 6 / 100;
			int32 edgeY = height * 6 / 100;

			int64 total = 0, nonBlack = 0;
			int64 edgeTotal = 0, edgeNonBlack = 0;
			int64 sumR = 0, sumG = 0, sumB = 0;

			for (int32 y = 0; y < height; y += 5) {
				uint8* row = bits + y * bpr;
				bool edgeRow = y < edgeY || y >= height - edgeY;
				for (int32 x = 0; x < width; x += 5) {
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
						printf("unsupported color space\n");
						delete bitmap;
						return 1;
					}
					bool isNonBlack = r > 16 || g > 16 || b > 16;
					total++;
					sumR += r;
					sumG += g;
					sumB += b;
					if (isNonBlack)
						nonBlack++;
					if (edgeRow || x < edgeX || x >= width - edgeX) {
						edgeTotal++;
						if (isNonBlack)
							edgeNonBlack++;
					}
				}
			}

			printf("%" B_PRId64 " %.2f %.2f %" B_PRId64 " %" B_PRId64
				" %" B_PRId64 "\n",
				(now - start) / 1000,
				total > 0 ? 100.0 * nonBlack / total : 0.0,
				edgeTotal > 0 ? 100.0 * edgeNonBlack / edgeTotal : 0.0,
				total > 0 ? sumR / total : 0,
				total > 0 ? sumG / total : 0,
				total > 0 ? sumB / total : 0);
			fflush(stdout);
			delete bitmap;
		}

		next += intervalUs;
		if (next - start >= durationUs)
			break;
		snooze_until(next, B_SYSTEM_TIMEBASE);
	}
	return 0;
}
