/*
 * BrightnessSaver — a screen saver module that turns the backlight
 * (mostly) off while the saver is running.
 *
 * Haiku's blanker only paints the screen black; it never touches the
 * backlight, so on machines whose accelerant does not cut the panel
 * on blank the display stays lit behind a black picture. This module
 * closes that gap using nothing but the public BScreen API:
 *
 *   StartSaver: remember the current brightness, run the configured
 *               turn-off sequence (optional countdown with big
 *               numerals over the captured desktop, then the one
 *               selected turn-off style — instant, brightness fade,
 *               or CRT power-off collapse), ending at brightness 0.
 *   StopSaver:  restore the remembered brightness, instantly.
 *
 * The brightness ramp runs on a dedicated animation thread that
 * steps every 8 ms from the elapsed time, instead of once per Draw()
 * call. On the VersaPro the Draw()-driven ramp of the previous
 * version was delivered as ~2% steps every ~45 ms (clearly visible
 * stepping); the thread delivers steps at the driver's own
 * granularity (measured ~937 distinct levels over 0..1 there).
 *
 * If the display does not support brightness control at all
 * (GetBrightness() returns B_UNSUPPORTED), the module silently stays
 * a plain black screen saver, exactly like the original version.
 *
 * About the CRT "power-on" effect: it is not offered. A probe module
 * verified on real hardware that, by the time StopSaver() runs, the
 * stock screen_blanker has already hidden and destroyed the saver's
 * window, so the module has no visible surface to animate on during
 * dismissal. See the README for the full evidence.
 *
 * v4 notes: the countdown numeral is drawn directly over the
 * captured desktop with a dark outline (no backing panel), the
 * settings view wraps its long texts by hand so nothing overflows
 * the preferences' settings box, and the module keeps a small
 * diagnostic log at ~/BrightnessSaver.log (instantiation settings,
 * the loaded image path, StartSaver/StopSaver events and every
 * SetBrightness() result). The log exists because the user reported
 * "the fade does not happen" while agent-side measurements showed
 * the ramp being delivered; it is plain file I/O (never syslog)
 * and silently does nothing when it cannot be opened.
 *
 * v5 notes: the brightness timeline is decoupled from the CRT
 * drawing. Until v4 a single duration drove both, and the CRT
 * duration won whenever the effect was enabled — so with the CRT
 * effect on and the fade at 0 (the combination the user's saved
 * settings held), the fade slider was inert and the backlight
 * followed only the 0.8 s CRT timeline: from the user's seat,
 * "the fade does not happen". Now the fade slider owns the
 * timeline whenever it is above zero; the CRT effect only
 * decides what is drawn during that window. The CRT duration
 * applies only while the fade is 0.
 *
 * v6 notes: the fade is mapped through a perceptual curve,
 * value = start * (1 - t/T)^2.2, instead of falling linearly in
 * the BScreen value. On the VersaPro (Intel HD 515,
 * intel_extreme) the value's upper range changes the panel's
 * light output very little; the visible change concentrates in
 * the low values. A value-linear ramp therefore reads as "a
 * long nothing, then a sudden drop at the end" — in the user's
 * own logged run (fade 2.7 s) he dismissed the saver after
 * ~1 s with the value still at ~0.70 and nothing visibly
 * happening, while discrete sets to low values darken the
 * screen immediately. The gamma curve makes the ramp roughly
 * linear in perceived light and still lands on exactly 0 at
 * t = T. Value-linear is not light-linear on this panel.
 *
 * v7 notes: the brightness actuation was moved out of the
 * module into a separate one-shot application,
 * BrightnessSaverHelper, on the theory that the blanker/module
 * execution context was suppressing the module's own sets.
 * That theory was wrong — see the v8 notes. The helper is
 * removed again in v9.
 *
 * v8 notes: the fade phase now keeps the captured desktop
 * picture on screen until the ramp completes. Until v7, Draw()
 * painted the picture black from the first fade frame ("a plain
 * fade, whose picture is black anyway") — so at saver start the
 * picture vanished instantly, and whatever the backlight did
 * afterwards had nothing visible to act on: from the user's
 * seat the saver blacked out instead of fading, no matter how
 * correctly the ramp was delivered. The capture is therefore
 * now also taken whenever a fade will run (not only for the
 * countdown or the CRT effect), and Draw() shows it for the
 * whole brightness phase; the screen goes black only after the
 * ramp duration has elapsed.
 *
 * v9 notes: the helper process of v7 is gone. It was a
 * workaround for a misdiagnosis: the fade had been invisible
 * not because the module's brightness sets were suppressed
 * (they never were), but because Draw() blacked out the
 * picture the ramp was supposed to fade (v8). With that
 * fixed, the module's own animation-thread ramp — the v6
 * path, gamma curve and all — is the only mechanism again,
 * and the helper application, its state file and the
 * generation counter are removed. The restore in StopSaver
 * is the module's own set, as it was before v7.
 *
 * v10 notes: the turn-off style is now a single exclusive
 * setting — instant, fade, or CRT effect — replacing the
 * independent fade-time and CRT-mode settings whose hidden
 * priority rule (the v5 _RampDuration() source selection)
 * made one slider silently override the other. Exactly one
 * behaviour runs per activation; the duration comes from the
 * selected mode only, and in the settings view only the
 * selected mode's duration slider is enabled. Archives from
 * earlier versions carry no "offMode" field and are migrated
 * on load: CRT on -> CRT mode, else a fade time above zero
 * -> fade mode, else instant.
 *
 * Original code, written for the renkuos-machine-patches collection
 * as a supplementary tool. Distributed under the MIT License.
 */


#include "BrightnessSaver.h"

#include <Bitmap.h>
#include <File.h>
#include <FindDirectory.h>
#include <Font.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <Screen.h>

#include <Slider.h>
#include <String.h>
#include <StringView.h>
#include <View.h>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>


// Settings field names in the module state message.
static const char* kCountdownField = "countdownSeconds";
static const char* kOffModeField = "offMode";
static const char* kFadeField = "fadeTenths";
static const char* kCRTOffField = "crtOffTenths";

// Read only for migration: the pre-v10 CRT on/off setting. (v2
// also stored a "both" value of 2; any nonzero value meant the
// CRT effect was on.)
static const char* kLegacyCRTModeField = "crtMode";

// Turn-off modes (v10): exactly one style runs per activation.
enum {
	kOffInstant = 0,	// straight to 0, picture straight to black
	kOffFade = 1,		// brightness ramp, picture held while it dims
	kOffCRT = 2			// CRT collapse, brightness following it
};

// Configuration view messages.
enum {
	kMsgCountdown = 'cntd',
	kMsgOffMode = 'offm',
	kMsgFade = 'fade',
	kMsgCRTOff = 'crto'
};

// Brightness animation thread pacing: one step every 8 ms.
static const bigtime_t kAnimStepUs = 8000;

// Perceptual fade curve exponent (see the v6 notes at the top of
// this file): the fade is linear in perceived light, not in the
// BScreen value.
static const double kFadeGamma = 2.2;


static int32
_Clamp(int32 value, int32 min, int32 max)
{
	if (value < min)
		return min;
	if (value > max)
		return max;
	return value;
}


// Brightness at fade progress (0..1) under the perceptual curve:
// start * (1 - progress)^gamma. Exactly `start` at progress 0
// and exactly 0 at progress 1.
static float
_FadeValue(float start, double progress)
{
	double remaining = 1.0 - progress;
	if (remaining <= 0.0)
		return 0.0f;
	return (float)(start * pow(remaining, kFadeGamma));
}


//	#pragma mark - Diagnostic log


// One-shot log line: appends a single timestamped line to
// ~/BrightnessSaver.log. Used for rare events (instantiation,
// StartSaver / StopSaver entry points). All failures are silent —
// the log must never change the module's behaviour.
static void
_LogEvent(const char* format, ...)
{
	BPath path;
	if (find_directory(B_USER_DIRECTORY, &path) != B_OK
		|| path.Append("BrightnessSaver.log") != B_OK)
		return;
	FILE* file = fopen(path.Path(), "a");
	if (file == NULL)
		return;

	bigtime_t now = system_time();
	fprintf(file, "[%" B_PRId64 ".%06" B_PRId64 "] ",
		now / 1000000, now % 1000000);
	va_list args;
	va_start(args, format);
	vfprintf(file, format, args);
	va_end(args);
	fputc('\n', file);
	fclose(file);
}


BScreenSaver*
instantiate_screen_saver(BMessage* message, image_id image)
{
	return new BrightnessSaver(message, image);
}


//	#pragma mark - BrightnessSaver


BrightnessSaver::BrightnessSaver(BMessage* archive, image_id id)
	:
	BScreenSaver(archive, id),
	fCountdownSeconds(0),
	fOffMode(kOffInstant),
	fFadeTenths(0),
	fCRTOffTenths(6),
	fSavedBrightness(0.0f),
	fBrightnessSaved(false),
	fRunStart(0),
	fCapture(NULL),
	fCRTCapture(NULL),
	fAnimThread(-1),
	fStopRequested(false),
	fLastDrawnNumber(-2),
	fImage(id),
	fLog(NULL)
{
	const char* migratedFrom = NULL;
	if (archive != NULL) {
		int32 value;
		if (archive->FindInt32(kCountdownField, &value) == B_OK)
			fCountdownSeconds = _Clamp(value, 0, 10);
		if (archive->FindInt32(kFadeField, &value) == B_OK)
			fFadeTenths = _Clamp(value, 0, 30);
		if (archive->FindInt32(kCRTOffField, &value) == B_OK)
			fCRTOffTenths = _Clamp(value, 2, 20);
		if (archive->FindInt32(kOffModeField, &value) == B_OK) {
			fOffMode = _Clamp(value, kOffInstant, kOffCRT);
		} else {
			// Pre-v10 archive: no explicit mode. Migrate from
			// the old independent settings — CRT on wins, then
			// a nonzero fade time, else instant.
			int32 legacyCRTMode = 0;
			archive->FindInt32(kLegacyCRTModeField, &legacyCRTMode);
			if (legacyCRTMode != 0) {
				fOffMode = kOffCRT;
				migratedFrom = "legacy crtMode";
			} else if (fFadeTenths > 0) {
				fOffMode = kOffFade;
				migratedFrom = "legacy fadeTenths";
			} else {
				fOffMode = kOffInstant;
				migratedFrom = "legacy defaults";
			}
		}
	}

	// Diagnostic: record which physical module file this process
	// loaded and exactly which settings it was handed. (Added in
	// v4 while chasing a "the fade does not happen" report that
	// agent-side tests could not reproduce — see the README.)
	image_info info;
	const char* imageName = "(unknown)";
	if (get_image_info(fImage, &info) == B_OK)
		imageName = info.name;
	_LogEvent("instantiate image=%s archive=%s countdown=%" B_PRId32
		" offMode=%" B_PRId32 " fadeTenths=%" B_PRId32
		" crtOffTenths=%" B_PRId32 " migrated=%s",
		imageName, archive != NULL ? "yes" : "NULL",
		fCountdownSeconds, fOffMode, fFadeTenths, fCRTOffTenths,
		migratedFrom != NULL ? migratedFrom : "no");
}


BrightnessSaver::~BrightnessSaver()
{
	_StopAnimation();
	_DeleteCapture();
	_CloseRunLog();
}


status_t
BrightnessSaver::SaveState(BMessage* into) const
{
	if (into == NULL)
		return B_BAD_VALUE;

	into->AddInt32(kCountdownField, fCountdownSeconds);
	into->AddInt32(kOffModeField, fOffMode);
	into->AddInt32(kFadeField, fFadeTenths);
	into->AddInt32(kCRTOffField, fCRTOffTenths);
	return B_OK;
}


double
BrightnessSaver::_Elapsed() const
{
	return (system_time() - fRunStart) / 1000000.0;
}


double
BrightnessSaver::_OffDuration() const
{
	// The duration comes from the selected turn-off mode only
	// (v10): there is no priority rule between the fade and CRT
	// settings any more. Instant has no duration — the
	// animation thread drops the brightness straight to 0.
	switch (fOffMode) {
		case kOffFade:
			return fFadeTenths / 10.0;
		case kOffCRT:
			return fCRTOffTenths / 10.0;
		default:
			return 0.0;
	}
}


void
BrightnessSaver::_OpenRunLog()
{
	_CloseRunLog();
	BPath path;
	if (find_directory(B_USER_DIRECTORY, &path) != B_OK
		|| path.Append("BrightnessSaver.log") != B_OK)
		return;
	fLog = fopen(path.Path(), "a");
}


void
BrightnessSaver::_CloseRunLog()
{
	if (fLog != NULL) {
		fclose(fLog);
		fLog = NULL;
	}
}


status_t
BrightnessSaver::StartSaver(BView* view, bool preview)
{
	// The picture is plain black, in the preview as well.
	view->SetViewColor(0, 0, 0);
	view->SetLowColor(0, 0, 0);

	// The preferences preview must not have side effects on the
	// real display, so only touch the brightness for a real run.
	if (preview) {
		_LogEvent("StartSaver preview — no action");
		return B_OK;
	}

	_OpenRunLog();
	_LogEvent("StartSaver run: countdown=%" B_PRId32
		" offMode=%s fadeTenths=%" B_PRId32
		" crtOffTenths=%" B_PRId32 " offDuration=%.2f",
		fCountdownSeconds,
		fOffMode == kOffFade ? "fade"
			: fOffMode == kOffCRT ? "crt" : "instant",
		fFadeTenths, fCRTOffTenths, _OffDuration());

	SetTickSize(16000);

	BScreen screen;
	float value = 0.0f;
	status_t status = screen.GetBrightness(&value);
	_LogEvent("StartSaver GetBrightness -> %s (0x%" B_PRIx32
		") value=%.4f", strerror(status), (uint32)status, value);
	if (status != B_OK) {
		// Brightness not supported on this display: do nothing
		// and stay a plain black screen saver.
		_CloseRunLog();
		return B_OK;
	}
	fSavedBrightness = value;
	fBrightnessSaved = true;
	fRunStart = system_time();
	fLastDrawnNumber = -2;

	// Capture the desktop now, while the saver window has not been
	// shown yet and the frame buffer still holds the live desktop.
	// The capture is the countdown backdrop, the CRT collapse
	// source and (since v8) the picture shown during the fade
	// phase. It is taken whenever any of those will run — in
	// particular whenever a fade is configured, even with no
	// countdown and no CRT effect. If the capture fails, all of
	// them fall back to black.
	if (fCountdownSeconds > 0 || _OffDuration() > 0.0) {
		BBitmap* bitmap = NULL;
		if (screen.GetBitmap(&bitmap, false) == B_OK && bitmap != NULL)
			fCapture = bitmap;
		_LogEvent("StartSaver capture: %s",
			fCapture != NULL ? "ok" : "failed (black fallback)");
	}
	if (fOffMode == kOffCRT && fCapture != NULL)
		_MakeCRTCapture();

	// The animation thread owns the timeline from here: it waits
	// out the countdown and then runs the brightness ramp itself.
	// With neither a countdown nor a ramp configured it drops the
	// brightness straight to 0 at once.
	_LogEvent("StartSaver: animation thread starting");
	_StartAnimation();
	return B_OK;
}


void
BrightnessSaver::StopSaver()
{
	// Stop the animation thread first, so its next step cannot
	// overwrite the restore below.
	_StopAnimation();
	_DeleteCapture();

	if (!fBrightnessSaved) {
		_LogEvent("StopSaver: nothing saved, no restore");
		_CloseRunLog();
		return;
	}
	fBrightnessSaved = false;

	// Instant restore, always — even when dismissed in the middle
	// of the countdown or an effect. The animation thread has
	// already been stopped above, so this set cannot be
	// overwritten by a ramp step.
	status_t status = _SetBrightness(fSavedBrightness);
	_LogEvent("StopSaver: restored %.4f -> %s (0x%" B_PRIx32 ")",
		fSavedBrightness, strerror(status), (uint32)status);
	_CloseRunLog();
}


status_t
BrightnessSaver::_SetBrightness(float value)
{
	BScreen screen;
	status_t status = screen.SetBrightness(value);
	if (fLog != NULL) {
		bigtime_t now = system_time();
		fprintf(fLog, "[%" B_PRId64 ".%06" B_PRId64 "] set %.4f"
			" -> %s (0x%" B_PRIx32 ")\n",
			now / 1000000, now % 1000000, value, strerror(status),
			(uint32)status);
		fflush(fLog);
	}
	return status;
}


void
BrightnessSaver::_DeleteCapture()
{
	delete fCapture;
	fCapture = NULL;
	delete fCRTCapture;
	fCRTCapture = NULL;
}


void
BrightnessSaver::_MakeCRTCapture()
{
	// Pre-scale the capture to half size, once. The collapse
	// animation scales this smaller bitmap up into the shrinking
	// band on every frame; scaling the full-size capture instead
	// costs several times more per frame and capped the animation
	// at a visibly steppy rate on the test machine. The slight
	// softness is invisible in practice — a collapsing raster is
	// not sharp to begin with.
	BRect bounds = fCapture->Bounds();
	BRect halfBounds(0, 0, (bounds.Width() - 1) / 2,
		(bounds.Height() - 1) / 2);
	BBitmap* half = new BBitmap(halfBounds, B_RGB32, true);
	if (half == NULL || !half->IsValid()) {
		delete half;
		return;
	}

	BView* view = new BView(half->Bounds(), "crtScale",
		B_FOLLOW_NONE, B_WILL_DRAW);
	half->AddChild(view);
	if (half->Lock()) {
		view->DrawBitmap(fCapture, fCapture->Bounds(), half->Bounds());
		view->Sync();
		half->Unlock();
	}

	fCRTCapture = half;
}


//	#pragma mark - Brightness animation thread


status_t
BrightnessSaver::_AnimateEntry(void* data)
{
	((BrightnessSaver*)data)->_Animate();
	return B_OK;
}


void
BrightnessSaver::_StartAnimation()
{
	fStopRequested = false;
	fAnimThread = spawn_thread(_AnimateEntry, "BrightnessSaver anim",
		B_NORMAL_PRIORITY, this);
	if (fAnimThread >= 0)
		resume_thread(fAnimThread);
}


void
BrightnessSaver::_StopAnimation()
{
	if (fAnimThread < 0)
		return;
	fStopRequested = true;
	status_t dummy;
	wait_for_thread(fAnimThread, &dummy);
	fAnimThread = -1;
}


void
BrightnessSaver::_Animate()
{
	const double countdownEnd = fCountdownSeconds;
	const double duration = _OffDuration();
	const double fadeEnd = countdownEnd + duration;
	bool atZero = false;
	bool fadeLogged = false;

	_LogEvent("anim: start saved=%.4f countdown=%.1f duration=%.2f",
		fSavedBrightness, countdownEnd, duration);

	bigtime_t next = system_time();
	while (!fStopRequested) {
		double elapsed = _Elapsed();

		if (elapsed >= countdownEnd) {
			if (!fadeLogged) {
				_LogEvent("anim: countdown over at %.3f s,"
					" brightness phase begins", elapsed);
				fadeLogged = true;
			}
			if (duration <= 0.0) {
				// Instant mode (or a zero-length duration): drop
				// straight to 0 at the end of the countdown.
				if (!atZero) {
					_SetBrightness(0.0f);
					atZero = true;
					_LogEvent("anim: dropped to 0 (instant)");
				}
			} else if (elapsed >= fadeEnd) {
				if (!atZero) {
					_SetBrightness(0.0f);
					atZero = true;
					_LogEvent("anim: ramp complete, at 0");
				}
			} else {
				double progress = (elapsed - countdownEnd) / duration;
				_SetBrightness(_FadeValue(fSavedBrightness, progress));
			}
		}

		next += kAnimStepUs;
		bigtime_t now = system_time();
		if (next < now)
			next = now + kAnimStepUs;
		snooze_until(next, B_SYSTEM_TIMEBASE);
	}

	_LogEvent("anim: thread exiting (atZero=%s)", atZero ? "yes" : "no");
}


//	#pragma mark - Drawing


void
BrightnessSaver::Draw(BView* view, int32 frame)
{
	BRect bounds = view->Bounds();

	if (!fBrightnessSaved) {
		// Preview, or brightness unsupported: plain black.
		view->SetHighColor(0, 0, 0);
		view->FillRect(bounds);
		return;
	}

	double elapsed = _Elapsed();
	double countdownEnd = fCountdownSeconds;

	if (elapsed < countdownEnd) {
		int32 remaining = fCountdownSeconds - (int32)elapsed;
		if (remaining != fLastDrawnNumber) {
			_DrawCountdown(view, remaining);
			fLastDrawnNumber = remaining;
		}
		return;
	}

	double duration = _OffDuration();
	if (fOffMode == kOffCRT && duration > 0.0
			&& elapsed < countdownEnd + duration) {
		float progress = (float)((elapsed - countdownEnd) / duration);
		_DrawCRTOff(view, progress);
		return;
	}

	if (duration > 0.0 && elapsed < countdownEnd + duration
		&& fCapture != NULL) {
		// Fade phase (v8): keep the captured desktop on screen
		// while the backlight ramps down over it, so there is a
		// picture for the ramp to visibly fade. Until v7 this
		// phase painted black from the first frame and the
		// picture vanished instantly at saver start. The screen
		// goes black only once the ramp has completed (below).
		view->DrawBitmap(fCapture, fCapture->Bounds(), bounds);
		return;
	}

	// Fully dark: the ramp has completed, or there is nothing
	// to show.
	view->SetHighColor(0, 0, 0);
	view->FillRect(bounds);
}


void
BrightnessSaver::_DrawCountdown(BView* view, int32 number)
{
	BRect bounds = view->Bounds();

	// Backdrop: the desktop captured at saver start, so the
	// countdown appears over what was on screen. (A truly live
	// overlay is impossible inside a saver module — the desktop
	// stops drawing once the saver owns the screen.) Fall back to
	// black when there is no capture.
	if (fCapture != NULL)
		view->DrawBitmap(fCapture, fCapture->Bounds(), bounds);
	else {
		view->SetHighColor(0, 0, 0);
		view->FillRect(bounds);
	}

	BString text;
	text << number;

	BFont font(be_bold_font);
	font.SetSize(bounds.Height() * 0.55f);
	view->SetFont(&font);

	font_height height;
	font.GetHeight(&height);
	float textWidth = view->StringWidth(text);
	float x = bounds.left + (bounds.Width() - textWidth) / 2;
	float y = bounds.top + (bounds.Height()
		- (height.ascent + height.descent)) / 2 + height.ascent;

	// The numeral is drawn directly over the captured desktop —
	// no backing panel (v4: the translucent dark panel of v3 was
	// rejected in the user's eye-check). A dark outline keeps it
	// legible over bright content: the string is drawn in black
	// at the eight neighbouring offsets, then in white on top.
	float outline = std::max(2.0f, height.ascent * 0.03f);
	view->SetHighColor(0, 0, 0);
	for (int32 dx = -1; dx <= 1; dx++) {
		for (int32 dy = -1; dy <= 1; dy++) {
			if (dx == 0 && dy == 0)
				continue;
			view->DrawString(text,
				BPoint(x + dx * outline, y + dy * outline));
		}
	}

	view->SetHighColor(255, 255, 255);
	view->DrawString(text, BPoint(x, y));
}


void
BrightnessSaver::_DrawCRTOff(BView* view, float progress)
{
	BRect bounds = view->Bounds();

	if (fCapture == NULL) {
		// No capture to collapse (capture failed): the brightness
		// ramp still applies, the picture just stays black.
		view->SetHighColor(0, 0, 0);
		view->FillRect(bounds);
		return;
	}

	// Prefer the half-size copy as the scaling source (cheaper per
	// frame); fall back to the full capture if it could not be made.
	BBitmap* source = fCRTCapture != NULL ? fCRTCapture : fCapture;

	float centerY = (bounds.top + bounds.bottom) / 2;

	if (progress < 0.75f) {
		// Collapse: the whole picture is squeezed vertically into
		// a shrinking band around the centre line, growing brighter
		// as it is compressed, like a CRT losing its vertical sweep.
		// Only the areas outside the band are painted black — the
		// band itself is fully covered by the bitmap — instead of
		// filling the whole screen first.
		float t = progress / 0.75f;
		float bandHeight = bounds.Height() * (1.0f - t) + 3.0f;
		BRect band(bounds.left, centerY - bandHeight / 2, bounds.right,
			centerY + bandHeight / 2);

		view->SetHighColor(0, 0, 0);
		if (band.top > bounds.top)
			view->FillRect(BRect(bounds.left, bounds.top, bounds.right,
				band.top - 1));
		if (band.bottom < bounds.bottom)
			view->FillRect(BRect(bounds.left, band.bottom + 1,
				bounds.right, bounds.bottom));

		view->DrawBitmap(source, source->Bounds(), band);

		// Bloom: add white over the band, stronger as it collapses.
		uint8 bloom = (uint8)(100 * t);
		view->SetDrawingMode(B_OP_ADD);
		view->SetHighColor(bloom, bloom, bloom);
		view->FillRect(band);
		view->SetDrawingMode(B_OP_COPY);
	} else {
		view->SetHighColor(0, 0, 0);
		view->FillRect(bounds);
		// The remaining bright line shrinks horizontally into a
		// dot, then is gone.
		float t = (progress - 0.75f) / 0.25f;
		float halfWidth = bounds.Width() / 2 * (1.0f - t) + 2.0f;
		float centerX = (bounds.left + bounds.right) / 2;
		view->SetHighColor(255, 255, 255);
		view->FillRect(BRect(centerX - halfWidth, centerY - 1.5f,
			centerX + halfWidth, centerY + 1.5f));
	}
}


//	#pragma mark - Configuration view


//	#pragma mark - Configuration view


// The settings view is laid out by hand (explicit frames), not
// with the layout kit. History: the group layout's minimum sizes
// repeatedly pushed controls past the edge of the preferences'
// settings box — a BStringView's unwrapped minimum width in v3,
// and in the real preferences the view is not guaranteed the
// size it had when StartConfig() ran, while a layout-managed
// child keeps the size the layout computed. With explicit frames
// every control is positioned inside the view's actual bounds
// by construction, and the view follows the config view's size
// (B_FOLLOW_ALL + FrameResized), so nothing can protrude.


#include <vector>


// Wraps `text` into lines of at most maxWidth pixels (plain
// font), appending them to `lines`. The wrap width carries a
// safety margin at the call site: on the test machine the
// app_server draws glyphs ~10% wider than BFont::StringWidth()
// reports (measured in the real preferences in v4), so callers
// wrap to 88% of the available width.
static void
_WrapText(const char* text, float maxWidth, std::vector<BString>& lines)
{
	BFont font(be_plain_font);
	const float spaceWidth = font.StringWidth(" ");

	BString line;
	float lineWidth = 0.0f;
	const char* p = text;
	while (*p != '\0') {
		const char* start = p;
		while (*p != '\0' && *p != ' ')
			p++;
		BString word(start, (int32)(p - start));
		while (*p == ' ')
			p++;
		float wordWidth = font.StringWidth(word.String());
		if (line.Length() > 0
			&& lineWidth + spaceWidth + wordWidth > maxWidth) {
			lines.push_back(line);
			line = word;
			lineWidth = wordWidth;
		} else {
			if (line.Length() > 0) {
				line << " ";
				lineWidth += spaceWidth;
			}
			line << word;
			lineWidth += wordWidth;
		}
	}
	if (line.Length() > 0)
		lines.push_back(line);
}


class BrightnessSaverSettingsView : public BView {
public:
								BrightnessSaverSettingsView(
									BrightnessSaver* saver,
									float configWidth);
	virtual	void				AttachedToWindow();
	virtual	void				MessageReceived(BMessage* message);
	virtual	void				FrameResized(float newWidth,
									float newHeight);

private:
			void				_UpdateLabels();
			void				_UpdateEnabledStates();
			void				_LayoutViews();
			void				_AddRow(BView* view, float height,
									float gap);
			void				_AddTextRows(const char* text,
									float wrapWidth, float gap);

			BrightnessSaver*	fSaver;
			BSlider*			fCountdownSlider;
			BSlider*			fFadeSlider;
			BSlider*			fCRTOffSlider;

			struct Row {
				BView*			view;
				float			height;
				float			gap;
			};
			std::vector<Row>	fRows;
};


BrightnessSaverSettingsView::BrightnessSaverSettingsView(
	BrightnessSaver* saver, float configWidth)
	:
	BView("BrightnessSaverSettings", B_WILL_DRAW),
	fSaver(saver),
	fCountdownSlider(NULL),
	fFadeSlider(NULL),
	fCRTOffSlider(NULL)
{
	SetViewColor(ui_color(B_PANEL_BACKGROUND_COLOR));

	// Text lines are wrapped to 88% of the config width (see
	// _WrapText for why).
	const float wrapWidth = (configWidth - 8.0f) * 0.88f;

	BStringView* title = new BStringView("title", "BrightnessSaver");
	title->SetFont(be_bold_font);
	_AddRow(title, 18.0f, 0.0f);

	_AddTextRows(
		"Turns the backlight off while the screen saver runs, "
		"after an optional countdown.",
		wrapWidth, 10.0f);

	fCountdownSlider = new BSlider("countdown", "",
		new BMessage(kMsgCountdown), 0, 10, B_HORIZONTAL);
	fCountdownSlider->SetHashMarks(B_HASH_MARKS_BOTTOM);
	fCountdownSlider->SetHashMarkCount(11);
	fCountdownSlider->SetValue(saver->CountdownSeconds());
	_AddRow(fCountdownSlider, 40.0f, 10.0f);

	// The turn-off style selector (v10): exactly one of the
	// three styles is active, and only its duration slider is
	// enabled (see _UpdateEnabledStates).
	BPopUpMenu* offMenu = new BPopUpMenu("");
	const char* modeNames[] = { "Instant", "Backlight fade",
		"CRT effect" };
	for (int32 i = 0; i < 3; i++) {
		BMessage* message = new BMessage(kMsgOffMode);
		message->AddInt32("mode", i);
		BMenuItem* item = new BMenuItem(modeNames[i], message);
		if (i == saver->OffMode())
			item->SetMarked(true);
		offMenu->AddItem(item);
	}
	BMenuField* offField = new BMenuField("offMode", "Turn-off:",
		offMenu);
	_AddRow(offField, 26.0f, 10.0f);

	fFadeSlider = new BSlider("fade", "", new BMessage(kMsgFade),
		0, 30, B_HORIZONTAL);
	fFadeSlider->SetHashMarks(B_HASH_MARKS_BOTTOM);
	fFadeSlider->SetHashMarkCount(16);
	fFadeSlider->SetValue(saver->FadeTenths());
	_AddRow(fFadeSlider, 40.0f, 6.0f);

	fCRTOffSlider = new BSlider("crtOff", "", new BMessage(kMsgCRTOff),
		2, 20, B_HORIZONTAL);
	fCRTOffSlider->SetHashMarks(B_HASH_MARKS_BOTTOM);
	fCRTOffSlider->SetHashMarkCount(10);
	fCRTOffSlider->SetValue(saver->CRTOffTenths());
	_AddRow(fCRTOffSlider, 40.0f, 6.0f);

	_AddTextRows(
		"Only the selected style runs, over its own time; "
		"the other slider is greyed out.",
		wrapWidth, 10.0f);
	_AddTextRows(
		"No CRT power-on effect: at wake-up the saver's "
		"window is already gone.",
		wrapWidth, 4.0f);

	_UpdateLabels();
	_UpdateEnabledStates();
}


void
BrightnessSaverSettingsView::_AddRow(BView* view, float height,
	float gap)
{
	Row row;
	row.view = view;
	row.height = height;
	row.gap = gap;
	fRows.push_back(row);
	AddChild(view);
}


void
BrightnessSaverSettingsView::_AddTextRows(const char* text,
	float wrapWidth, float gap)
{
	std::vector<BString> lines;
	_WrapText(text, wrapWidth, lines);
	for (size_t i = 0; i < lines.size(); i++) {
		BStringView* lineView = new BStringView("text",
			lines[i].String());
		_AddRow(lineView, 17.0f, i == 0 ? gap : 4.0f);
	}
}


void
BrightnessSaverSettingsView::_LayoutViews()
{
	// Position every row inside the view's actual bounds: full
	// width, stacked from the top. A row can only ever exceed
	// the bounds at the bottom (too many rows), which the
	// AttachedToWindow log line reports.
	float width = Bounds().Width();
	float height = Bounds().Height();
	float y = 0.0f;
	for (size_t i = 0; i < fRows.size(); i++) {
		y += fRows[i].gap;
		fRows[i].view->MoveTo(0.0f, y);
		fRows[i].view->ResizeTo(width, fRows[i].height);
		y += fRows[i].height;
	}
	(void)height;
}


void
BrightnessSaverSettingsView::AttachedToWindow()
{
	BView::AttachedToWindow();

	fCountdownSlider->SetTarget(this);
	fCountdownSlider->SetModificationMessage(new BMessage(kMsgCountdown));
	fFadeSlider->SetTarget(this);
	fFadeSlider->SetModificationMessage(new BMessage(kMsgFade));
	fCRTOffSlider->SetTarget(this);
	fCRTOffSlider->SetModificationMessage(new BMessage(kMsgCRTOff));

	BMenu* menu = NULL;
	if (BMenuField* field = dynamic_cast<BMenuField*>(
			FindView("offMode")))
		menu = field->Menu();
	if (menu != NULL)
		menu->SetTargetForItems(this);

	_LayoutViews();

	// Geometric self-check, logged once per host window: every
	// child's frame must be inside this view's bounds.
	BRect bounds = Bounds();
	int32 overflow = 0;
	float maxBottom = 0.0f;
	for (size_t i = 0; i < fRows.size(); i++) {
		BRect frame = fRows[i].view->Frame();
		if (frame.left < bounds.left || frame.top < bounds.top
			|| frame.right > bounds.right
			|| frame.bottom > bounds.bottom)
			overflow++;
		if (frame.bottom > maxBottom)
			maxBottom = frame.bottom;
	}
	_LogEvent("settings layout: view %.0f x %.0f, rows %d,"
		" content bottom %.0f, overflow %" B_PRId32,
		bounds.Width() + 1, bounds.Height() + 1, (int)fRows.size(),
		maxBottom, overflow);
}


void
BrightnessSaverSettingsView::FrameResized(float newWidth,
	float newHeight)
{
	BView::FrameResized(newWidth, newHeight);
	_LayoutViews();
}


void
BrightnessSaverSettingsView::_UpdateLabels()
{
	BString label;
	label.SetToFormat("Countdown before off: %" B_PRId32 " s",
		fSaver->CountdownSeconds());
	fCountdownSlider->SetLabel(label);

	label.SetToFormat("Backlight fade: %.1f s",
		fSaver->FadeTenths() / 10.0);
	fFadeSlider->SetLabel(label);

	label.SetToFormat("CRT effect: %.1f s",
		fSaver->CRTOffTenths() / 10.0);
	fCRTOffSlider->SetLabel(label);
}


void
BrightnessSaverSettingsView::_UpdateEnabledStates()
{
	// Only the selected turn-off style's duration slider is
	// enabled; the other is greyed out (not hidden), so the
	// exclusivity is visible in the view itself.
	fFadeSlider->SetEnabled(fSaver->OffMode() == kOffFade);
	fCRTOffSlider->SetEnabled(fSaver->OffMode() == kOffCRT);
}


void
BrightnessSaverSettingsView::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case kMsgCountdown:
			fSaver->SetCountdownSeconds(fCountdownSlider->Value());
			break;
		case kMsgOffMode:
		{
			int32 mode;
			if (message->FindInt32("mode", &mode) == B_OK)
				fSaver->SetOffMode(mode);
			break;
		}
		case kMsgFade:
			fSaver->SetFadeTenths(fFadeSlider->Value());
			break;
		case kMsgCRTOff:
			fSaver->SetCRTOffTenths(fCRTOffSlider->Value());
			break;
		default:
			BView::MessageReceived(message);
			return;
	}
	_UpdateLabels();
	_UpdateEnabledStates();
}


void
BrightnessSaver::StartConfig(BView* configView)
{
	_LogEvent("StartConfig: config view bounds %.0f x %.0f",
		configView->Bounds().Width() + 1,
		configView->Bounds().Height() + 1);
	BrightnessSaverSettingsView* view
		= new BrightnessSaverSettingsView(this,
			configView->Bounds().Width());
	view->ResizeTo(configView->Bounds().Width(),
		configView->Bounds().Height());
	// Follow the config view's size: the preferences may grant
	// a different size than the one seen here once its own
	// layout settles, and the settings view must never keep a
	// stale, larger size (its controls would protrude past the
	// settings box).
	view->SetResizingMode(B_FOLLOW_ALL);
	configView->AddChild(view);
}
