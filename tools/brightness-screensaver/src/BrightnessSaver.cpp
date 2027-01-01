/*
 * BrightnessSaver — a screen saver module that turns the backlight
 * (mostly) off while the saver is running.
 *
 * Haiku's blanker only paints the screen black; it never touches the
 * backlight, so on machines whose accelerant does not cut the panel
 * on blank the display stays lit behind a black picture. This module
 * closes that gap using nothing but the public BScreen API:
 *
 *   StartSaver: remember the current brightness, then set it to 0.
 *   StopSaver:  restore the remembered brightness.
 *
 * If the display does not support brightness control at all
 * (GetBrightness() returns B_UNSUPPORTED), the module silently stays
 * a plain black screen saver.
 *
 * Original code, written for the renkuos-machine-patches collection
 * as a supplementary tool. Distributed under the MIT License.
 */


#include "BrightnessSaver.h"

#include <DefaultSettingsView.h>
#include <Screen.h>
#include <View.h>


BScreenSaver*
instantiate_screen_saver(BMessage* message, image_id image)
{
	return new BrightnessSaver(message, image);
}


BrightnessSaver::BrightnessSaver(BMessage* archive, image_id id)
	:
	BScreenSaver(archive, id),
	fSavedBrightness(0.0f),
	fBrightnessSaved(false)
{
}


status_t
BrightnessSaver::StartSaver(BView* view, bool preview)
{
	// The picture is plain black, in the preview as well.
	view->SetViewColor(0, 0, 0);
	view->SetLowColor(0, 0, 0);

	// The preferences preview must not have side effects on the
	// real display, so only touch the brightness for a real run.
	if (preview)
		return B_OK;

	if (!fBrightnessSaved) {
		BScreen screen;
		float value = 0.0f;
		if (screen.GetBrightness(&value) != B_OK) {
			// Brightness not supported on this display: do nothing
			// and stay a plain black screen saver.
			return B_OK;
		}
		fSavedBrightness = value;
		fBrightnessSaved = true;
	}

	BScreen screen;
	screen.SetBrightness(0.0f);
	return B_OK;
}


void
BrightnessSaver::StopSaver()
{
	if (!fBrightnessSaved)
		return;
	fBrightnessSaved = false;

	BScreen screen;
	screen.SetBrightness(fSavedBrightness);
}


void
BrightnessSaver::Draw(BView* view, int32 frame)
{
	view->SetHighColor(0, 0, 0);
	view->FillRect(view->Bounds());
}


void
BrightnessSaver::StartConfig(BView* configView)
{
	BPrivate::BuildDefaultSettingsView(configView, "BrightnessSaver",
		"Black screen saver that turns the backlight off "
		"and restores the previous brightness when dismissed.");
}
