/*
 * BSample — test helper: sample the display brightness at a fixed
 * interval from a single process (precise timing, no per-sample
 * process-launch overhead) and print "elapsed_ms value" lines.
 *
 *   BSample <interval_ms> <duration_ms>
 *
 * Not part of the deliverable; used to measure the step density a
 * BrightnessSaver fade actually delivers on real hardware.
 */


#include <stdio.h>
#include <stdlib.h>

#include <Application.h>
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

	BApplication app("application/x-vnd.BrightnessSaver-bsample");

	BScreen screen;
	if (!screen.IsValid()) {
		printf("screen invalid\n");
		return 1;
	}

	bigtime_t start = system_time();
	bigtime_t next = start;
	while (true) {
		bigtime_t now = system_time();
		float value = -1.0f;
		status_t status = screen.GetBrightness(&value);
		printf("%" B_PRId64 " %f %s\n", (now - start) / 1000, value,
			status == B_OK ? "" : strerror(status));
		fflush(stdout);

		next += intervalUs;
		if (next - start >= durationUs)
			break;
		snooze_until(next, B_SYSTEM_TIMEBASE);
	}
	return 0;
}
