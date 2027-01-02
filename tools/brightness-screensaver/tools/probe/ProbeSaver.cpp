/*
 * ProbeSaver — TEMPORARY experiment module (not a deliverable).
 *
 * Purpose: settle the BrightnessSaver v2 "on-effect" premise on real
 * hardware. In StopSaver() it logs to syslog:
 *   1. whether BScreen::GetBitmap() at that moment returns the
 *      restored desktop (non-black) or still the saver's black,
 *   2. whether the saver window's thread is still alive,
 *   3. whether the module can re-Show() the (already hidden) saver
 *      window, draw into its view, and have that drawing actually
 *      reach the framebuffer (verified by a second GetBitmap()).
 * Brightness is restored at the end of StopSaver() like v1 does.
 */


#include <Bitmap.h>
#include <OS.h>
#include <Screen.h>
#include <ScreenSaver.h>
#include <View.h>
#include <Window.h>

#include <stdio.h>
#include <string.h>
#include <syslog.h>


class ProbeSaver : public BScreenSaver {
public:
								ProbeSaver(BMessage* archive, image_id id);
	virtual	status_t			StartSaver(BView* view, bool preview);
	virtual	void				StopSaver();
	virtual	void				Draw(BView* view, int32 frame);

private:
			void				_Analyze(BBitmap* shot, const char* tag,
									float patchCX, float patchCY);

			BView*				fView;
			BWindow*			fWindow;
			thread_id			fWindowThread;
			float				fSaved;
			bool				fSavedOK;
};


extern "C" _EXPORT BScreenSaver*
instantiate_screen_saver(BMessage* message, image_id image)
{
	return new ProbeSaver(message, image);
}


ProbeSaver::ProbeSaver(BMessage* archive, image_id id)
	:
	BScreenSaver(archive, id),
	fView(NULL),
	fWindow(NULL),
	fWindowThread(-1),
	fSaved(0.0f),
	fSavedOK(false)
{
}


status_t
ProbeSaver::StartSaver(BView* view, bool preview)
{
	view->SetViewColor(0, 0, 0);
	view->SetLowColor(0, 0, 0);
	if (preview)
		return B_OK;

	fView = view;
	fWindow = view->Window();
	if (fWindow != NULL)
		fWindowThread = fWindow->Thread();

	syslog(LOG_INFO, "PROBE StartSaver view=%p window=%p wthread=%" B_PRId32,
		view, fWindow, fWindowThread);

	BScreen screen;
	float value = 0.0f;
	if (screen.GetBrightness(&value) == B_OK) {
		fSaved = value;
		fSavedOK = true;
	}
	screen.SetBrightness(0.0f);
	return B_OK;
}


void
ProbeSaver::_Analyze(BBitmap* shot, const char* tag, float patchCX,
	float patchCY)
{
	BRect bounds = shot->Bounds();
	color_space space = shot->ColorSpace();
	int32 width = (int32)bounds.Width() + 1;
	int32 height = (int32)bounds.Height() + 1;
	uint8* bits = (uint8*)shot->Bits();
	int32 bpr = shot->BytesPerRow();

	int32 total = 0;
	int32 nonBlack = 0;
	uint32 sumR = 0, sumG = 0, sumB = 0;
	for (int32 y = 0; y < height; y += 53) {
		for (int32 x = 0; x < width; x += 47) {
			// B_RGB32/B_RGBA32 on little-endian: B,G,R,A
			uint8* p = bits + y * bpr + x * 4;
			uint8 b = p[0], g = p[1], r = p[2];
			if (r > 16 || g > 16 || b > 16)
				nonBlack++;
			sumR += r; sumG += g; sumB += b;
			total++;
		}
	}

	// sample the patch-center pixel (normalized coords 0..1)
	int32 px = (int32)(patchCX * (width - 1));
	int32 py = (int32)(patchCY * (height - 1));
	uint8* p = bits + py * bpr + px * 4;

	syslog(LOG_INFO,
		"PROBE %s: space=%d %dx%d nonblack=%d/%d (%.0f%%) avg=(%u,%u,%u) "
		"patchSample=(%u,%u,%u)",
		tag, space, (int)width, (int)height, (int)nonBlack, (int)total,
		total ? 100.0 * nonBlack / total : 0.0,
		total ? sumR / total : 0, total ? sumG / total : 0,
		total ? sumB / total : 0, p[2], p[1], p[0]);
}


void
ProbeSaver::StopSaver()
{
	syslog(LOG_INFO, "PROBE StopSaver begin");

	// 1. What does the framebuffer hold right now (brightness still 0)?
	BScreen screen;
	BBitmap* shot = NULL;
	status_t status = screen.GetBitmap(&shot, false);
	if (status == B_OK && shot != NULL) {
		_Analyze(shot, "capture-at-stop", 0.16f, 0.16f);
		delete shot;
	} else
		syslog(LOG_INFO, "PROBE capture-at-stop failed: %s", strerror(status));

	// 2. Is the saver window's thread still alive?
	thread_info info;
	bool threadAlive = fWindowThread >= 0
		&& get_thread_info(fWindowThread, &info) == B_OK;
	syslog(LOG_INFO, "PROBE window thread %" B_PRId32 " alive=%d",
		fWindowThread, (int)threadAlive);

	// 3. Try to re-show the window and draw a red patch; verify via
	//    a second capture whether the patch reaches the framebuffer.
	if (threadAlive && fView != NULL) {
		BWindow* window = fView->Window();
		syslog(LOG_INFO, "PROBE view->Window()=%p (saved %p)", window,
			fWindow);
		if (window != NULL && window->LockWithTimeout(300000) == B_OK) {
			syslog(LOG_INFO, "PROBE window IsHidden=%d",
				(int)window->IsHidden());
			window->Show();
			BRect bounds = fView->Bounds();
			BRect patch(bounds.left, bounds.top,
				bounds.left + bounds.Width() / 3,
				bounds.top + bounds.Height() / 3);
			fView->SetHighColor(255, 0, 0);
			fView->FillRect(patch);
			fView->Sync();
			window->Sync();
			snooze(300000);

			BBitmap* shot2 = NULL;
			status = screen.GetBitmap(&shot2, false);
			if (status == B_OK && shot2 != NULL) {
				_Analyze(shot2, "capture-after-draw", 0.16f, 0.16f);
				delete shot2;
			} else {
				syslog(LOG_INFO, "PROBE capture-after-draw failed: %s",
					strerror(status));
			}
			window->Unlock();
		} else
			syslog(LOG_INFO, "PROBE window lock failed or window NULL");
	}

	if (fSavedOK) {
		BScreen screen2;
		screen2.SetBrightness(fSaved);
	}
	syslog(LOG_INFO, "PROBE StopSaver end");
}


void
ProbeSaver::Draw(BView* view, int32 frame)
{
	// The window is only shown (and its thread only running) after
	// StartSaver returns, so record the window thread here where it
	// is guaranteed valid.
	if (frame == 0 && fWindowThread < 0) {
		BWindow* window = view->Window();
		if (window != NULL) {
			fWindow = window;
			fWindowThread = window->Thread();
			syslog(LOG_INFO, "PROBE Draw0 window=%p wthread=%" B_PRId32,
				window, fWindowThread);
		}
	}
	view->SetHighColor(0, 0, 0);
	view->FillRect(view->Bounds());
}
