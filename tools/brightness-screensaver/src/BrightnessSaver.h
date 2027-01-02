/*
 * BrightnessSaver — a screen saver module that turns the backlight
 * (mostly) off while the saver is running.
 *
 * Original code, written for the renkuos-machine-patches collection
 * as a supplementary tool. Distributed under the MIT License.
 */

#ifndef BRIGHTNESS_SAVER_H
#define BRIGHTNESS_SAVER_H


#include <stdio.h>

#include <OS.h>
#include <ScreenSaver.h>


class BBitmap;


class BrightnessSaver : public BScreenSaver {
public:
								BrightnessSaver(BMessage* archive,
									image_id id);
	virtual						~BrightnessSaver();

	virtual	status_t			StartSaver(BView* view, bool preview);
	virtual	void				StopSaver();

	virtual	void				Draw(BView* view, int32 frame);

	virtual	void				StartConfig(BView* configView);
	virtual	status_t			SaveState(BMessage* into) const;

	// Settings accessors, used by the configuration view.
			int32				CountdownSeconds() const
									{ return fCountdownSeconds; }
			void				SetCountdownSeconds(int32 seconds)
									{ fCountdownSeconds = seconds; }
			int32				OffMode() const { return fOffMode; }
			void				SetOffMode(int32 mode) { fOffMode = mode; }
			int32				FadeTenths() const { return fFadeTenths; }
			void				SetFadeTenths(int32 tenths)
									{ fFadeTenths = tenths; }
			int32				CRTOffTenths() const { return fCRTOffTenths; }
			void				SetCRTOffTenths(int32 tenths)
									{ fCRTOffTenths = tenths; }

private:
			void				_StartAnimation();
			void				_StopAnimation();
			void				_Animate();
	static	status_t			_AnimateEntry(void* data);

			double				_Elapsed() const;
			double				_OffDuration() const;
			status_t			_SetBrightness(float value);
			void				_OpenRunLog();
			void				_CloseRunLog();
			void				_DrawCountdown(BView* view, int32 number);
			void				_DrawCRTOff(BView* view, float progress);
			void				_MakeCRTCapture();
			void				_DeleteCapture();

	// Settings (persisted via SaveState / the constructor archive).
			int32				fCountdownSeconds;	// 0 = no countdown
			int32				fOffMode;			// exclusive turn-off
												// style: 0 instant,
												// 1 fade, 2 CRT effect
			int32				fFadeTenths;		// fade time, 0.1 s units
												// (fade mode only)
			int32				fCRTOffTenths;		// CRT effect time,
												// 0.1 s units (CRT
												// mode only)

	// Runtime state.
			float				fSavedBrightness;
			bool				fBrightnessSaved;
			bigtime_t			fRunStart;		// system_time() at
												// StartSaver; the whole
												// turn-off timeline is
												// computed from this
			BBitmap*			fCapture;		// desktop at saver start
												// (countdown backdrop and
												// CRT collapse source)
			BBitmap*			fCRTCapture;	// half-size copy of the
												// capture; the collapse
												// scales this up per frame,
												// which is much cheaper
												// than scaling the full
												// capture every frame
			thread_id			fAnimThread;	// brightness animation
												// thread, -1 when none
			bool				fStopRequested;
			int32				fLastDrawnNumber;	// countdown redraw
													// suppression
			image_id			fImage;		// our own add-on image,
												// for the diagnostic log
			FILE*				fLog;		// per-run diagnostic log
												// (~/BrightnessSaver.log),
												// NULL when not logging
};


#endif	// BRIGHTNESS_SAVER_H
