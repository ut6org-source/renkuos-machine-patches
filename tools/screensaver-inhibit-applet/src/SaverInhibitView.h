/*
 * SaverInhibitView.h - Deskbar replicant view for the screensaver
 * inhibit applet.
 *
 * Original code, written for the RenkuOS machine-patches collection.
 * The view draws a small crescent-moon icon in the Deskbar tray and
 * hosts the inhibit engine: while inhibition is active it rewrites
 * the "timefade" field of the ScreenSaver settings (in place, the
 * input_server ScreenSaverFilter watches that file) to a value so
 * large the saver effectively never fires, and writes the user's
 * original value back when inhibition ends.
 *
 * Two independent conditions can hold an inhibition:
 *   - a timed inhibit (30 min / 1 hour / custom), cancellable, and
 *   - "audio is playing" (a producer connected to the system mixer),
 *     behind a persistent on/off toggle.
 * The original timefade is restored only when neither remains.
 *
 * Automatic release (a condition dropping) is not immediate: it
 * waits out a configurable release delay first. The idle time the
 * input_server accumulates during inhibition is already far past
 * the user's timefade, so restoring the value the moment the last
 * condition drops would fire the saver instantly (observed on the
 * VersaPro when audio playback ended). Manual cancel and the
 * quit/crash restore paths bypass the delay.
 */
#ifndef SAVER_INHIBIT_VIEW_H
#define SAVER_INHIBIT_VIEW_H

#include <OS.h>
#include <View.h>

class BMessage;
class BWindow;

extern const char* kDeskbarItemName;

// Message codes. The test harness (tools/InhibitTest) drives the view
// with the same messages the menu sends.
enum {
	kMsgInhibitTimed = 'timd',		// int32 "minutes"
	kMsgInhibitCancel = 'cncl',
	kMsgAudioToggle = 'atgl',		// flips, or bool "on" if present
	kMsgCustomRequest = 'cstm',
	kMsgSetReleaseDelay = 'rdly',	// int32 "seconds"
	kMsgDelayCustomRequest = 'rdlc',
	kMsgTick = 'tick',
	kMsgRemoveFromDeskbar = 'rmvd'
};


class SaverInhibitView : public BView {
public:
								SaverInhibitView();
								SaverInhibitView(BMessage* archive);
	virtual						~SaverInhibitView();

	// BView hooks
	virtual	void				AttachedToWindow();
	virtual	void				DetachedFromWindow();
	virtual	void				Draw(BRect updateRect);
	virtual	void				MouseDown(BPoint where);
	virtual	void				MessageReceived(BMessage* message);
	virtual	void				GetPreferredSize(float* _width,
									float* _height);

	// Replicant archiving
	virtual	status_t			Archive(BMessage* into,
									bool deep = true) const;
	static	BView*				Instantiate(BMessage* archive);

			bool				IsInhibiting() const { return fInhibiting; }

private:
			void				_Init();
			void				_RestoreStaleInhibition();
			void				_StartTicker();
			void				_StopTicker();
	static	int32				_TickerThread(void* data);
			void				_Tick();

			void				_Reconcile();
			void				_StartInhibit();
			void				_StopInhibit();

			void				_LoadOwnSettings();
			void				_SaveOwnSettings();
			bool				_PollAudioConnected();

			void				_ShowMenu(BPoint where);
			void				_OpenCustomWindow();
			void				_CloseCustomWindow();
			void				_OpenDelayWindow();
			void				_CloseDelayWindow();

			// Persisted state
			bool				fAudioToggleOn;
			int32				fReleaseDelaySeconds;

			// Timed inhibit
			bool				fTimedActive;
			bigtime_t			fDeadline;

			// Audio inhibit
			bool				fAudioConnected;
			int32				fTickCount;

			// Settings override currently in effect
			bool				fInhibiting;
			int32				fOriginalTimeFade;

			// Automatic release waiting out the release delay:
			// conditions have dropped but the override stays in
			// place until fReleaseDeadline. Cancelled if a
			// condition re-engages; bypassed by manual cancel
			// and by quit/crash restore.
			bool				fReleasePending;
			bigtime_t			fReleaseDeadline;

			bool				fStartupChecked;
			thread_id			fTickerThread;
			bool				fStopTicker;
			BWindow*			fCustomWindow;
			BWindow*			fDelayWindow;
};

#endif // SAVER_INHIBIT_VIEW_H
