/*
 * Shot — test helper: save the current screen contents to a PNG
 * file, so a GUI state (e.g. the ScreenSaver preferences with a
 * module's settings view open) can be inspected off-machine.
 *
 *   Shot <output.png>
 *
 * Not part of the deliverable.
 */


#include <stdio.h>
#include <string.h>

#include <Application.h>
#include <Bitmap.h>
#include <BitmapStream.h>
#include <File.h>
#include <Screen.h>
#include <TranslatorRoster.h>


int
main(int argc, char** argv)
{
	if (argc < 2) {
		fprintf(stderr, "usage: %s <output.png>\n", argv[0]);
		return 1;
	}

	BApplication app("application/x-vnd.BrightnessSaver-shot");

	BScreen screen;
	if (!screen.IsValid()) {
		fprintf(stderr, "screen invalid\n");
		return 1;
	}

	BBitmap* bitmap = NULL;
	if (screen.GetBitmap(&bitmap, false) != B_OK || bitmap == NULL) {
		fprintf(stderr, "GetBitmap failed\n");
		return 1;
	}
	printf("captured %.0f x %.0f\n", bitmap->Bounds().Width() + 1,
		bitmap->Bounds().Height() + 1);

	BBitmapStream stream(bitmap);
		// the stream takes ownership of the bitmap
	BFile file(argv[1], B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	status_t status = file.InitCheck();
	if (status == B_OK) {
		status = BTranslatorRoster::Default()->Translate(&stream, NULL,
			NULL, &file, B_PNG_FORMAT, 0);
	}
	BBitmap* detached = NULL;
	stream.DetachBitmap(&detached);
	delete detached;

	if (status != B_OK) {
		fprintf(stderr, "translate failed: %s\n", strerror(status));
		return 1;
	}
	printf("saved %s\n", argv[1]);
	return 0;
}
