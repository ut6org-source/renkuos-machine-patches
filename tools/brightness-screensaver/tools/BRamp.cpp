/*
 * BRamp — test helper: set the display brightness through a dense
 * ramp of requested values, reading back after each set, to measure
 * the granularity the BScreen path actually delivers (how many
 * distinct values come back for a dense request ramp).
 *
 *   BRamp <step>     e.g. BRamp 0.002  (0 -> 1 in 500 steps)
 *
 * Prints "set <requested> read <readback> pair_us <n>" lines and a
 * summary with the number of distinct readback values. Restores the
 * brightness found on entry when done.
 *
 * Not part of the deliverable.
 */


#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <Application.h>
#include <OS.h>
#include <Screen.h>


int
main(int argc, char** argv)
{
	if (argc < 2) {
		fprintf(stderr, "usage: %s <step>\n", argv[0]);
		return 1;
	}
	float step = (float)atof(argv[1]);
	if (step <= 0.0f || step > 1.0f) {
		fprintf(stderr, "bad step\n");
		return 1;
	}

	BApplication app("application/x-vnd.BrightnessSaver-bramp");

	BScreen screen;
	if (!screen.IsValid()) {
		printf("screen invalid\n");
		return 1;
	}

	float original = 1.0f;
	screen.GetBrightness(&original);

	float previous = -1.0f;
	int32 distinct = 0;
	int32 sets = 0;
	bigtime_t pairTotal = 0;

	for (float requested = 0.0f; requested <= 1.0001f;
			requested += step) {
		bigtime_t t0 = system_time();
		status_t status = screen.SetBrightness(requested);
		float readback = -1.0f;
		if (status == B_OK)
			status = screen.GetBrightness(&readback);
		bigtime_t pairUs = system_time() - t0;
		pairTotal += pairUs;
		sets++;
		if (readback != previous) {
			distinct++;
			previous = readback;
		}
		printf("set %.4f read %f pair_us %" B_PRId64 " %s\n",
			requested, readback, pairUs,
			status == B_OK ? "" : strerror(status));
		fflush(stdout);
		snooze(15000);
	}

	printf("summary: sets=%" B_PRId32 " distinct_readbacks=%" B_PRId32
		" avg_pair_us=%" B_PRId64 "\n", sets, distinct,
		sets > 0 ? pairTotal / sets : 0);

	screen.SetBrightness(original);
	return 0;
}
