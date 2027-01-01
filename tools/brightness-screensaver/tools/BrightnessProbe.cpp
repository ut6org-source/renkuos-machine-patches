/*
 * BrightnessProbe — test helper: read or set the display brightness
 * through BScreen, printing the status and the resulting value.
 *
 *   BrightnessProbe          -> print current brightness
 *   BrightnessProbe <value>  -> set brightness, then print readback
 *
 * Not part of the deliverable; used to verify BrightnessSaver on
 * real hardware by readback (before / during / after a saver run).
 */


#include <stdio.h>
#include <stdlib.h>

#include <Application.h>
#include <Screen.h>


int
main(int argc, char** argv)
{
	BApplication app("application/x-vnd.BrightnessSaver-probe");

	BScreen screen;
	if (!screen.IsValid()) {
		printf("screen invalid\n");
		return 1;
	}

	if (argc > 1) {
		float value = (float)atof(argv[1]);
		status_t status = screen.SetBrightness(value);
		printf("set %f -> status 0x%08" B_PRIx32 "\n", value, status);
		if (status != B_OK)
			return 1;
	}

	float value = 0.0f;
	status_t status = screen.GetBrightness(&value);
	printf("get -> status 0x%08" B_PRIx32 " value %f\n", status, value);
	return status == B_OK ? 0 : 1;
}
