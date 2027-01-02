/*
 * SaverInhibitView.cpp - Deskbar replicant view + inhibit engine.
 *
 * Original code. Structure follows the conventions used by the
 * Deskbar applets shipped in the Haiku/RenkuOS tree (an exported
 * instantiate_deskbar_item() plus a BView subclass), but the code
 * here is written from scratch for this applet.
 *
 * Inhibit mechanism: Haiku has no "inhibit the screen saver" API.
 * The input_server ScreenSaverFilter reads the flattened BMessage
 * file ~/config/settings/ScreenSaver_settings and node-watches it,
 * so this applet rewrites its "timefade" field IN PLACE (truncate +
 * flatten on the same node, exactly like ScreenSaverSettings::Save()
 * does; never tmp+rename, which would break the watch) to a value
 * of one year while inhibition is active, and writes the user's
 * original value back when it ends. The original is always read
 * fresh from the file at the moment inhibition starts.
 *
 * Crash safety: before touching the saver settings, the applet
 * persists {inhibiting, original timefade} in its own settings
 * file. If a later instance finds that state still marked active,
 * the previous instance died holding the override, so it writes
 * the original timefade back before doing anything else. That
 * restore is immediate; it does not wait out a release delay that
 * may have been pending when the previous instance died.
 *
 * Release delay (v1.1): when the last inhibit condition drops
 * (audio disconnected, timed inhibit expired), the override is
 * kept for a configurable delay before the original timefade is
 * written back. Without it the saver fired the instant playback
 * stopped: the idle time accumulated during inhibition is already
 * past the restored timefade. A condition re-engaging during the
 * delay cancels the pending release; manual cancel and quit
 * restore immediately.
 */

#include "SaverInhibitView.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <Button.h>
#include <Deskbar.h>
#include <Directory.h>
#include <File.h>
#include <FindDirectory.h>
#include <MediaDefs.h>
#include <MediaRoster.h>
#include <Menu.h>
#include <MenuItem.h>
#include <Message.h>
#include <Messenger.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <Screen.h>
#include <String.h>
#include <TextControl.h>
#include <Window.h>


const char* kDeskbarItemName = "SaverInhibit";

// timefade written while inhibiting: one year, in seconds (the field
// is int32 seconds; ScreenSaverSettings converts with * 1000000LL,
// so this cannot overflow, and no real idle period reaches it).
static const int32 kInhibitTimeFade = 60 * 60 * 24 * 365;

static const float kIconSize = 16.0f;

static const uint32 kMsgCustomOK = 'ccok';
static const uint32 kMsgCustomCancel = 'cccn';
static const uint32 kMsgCustomCloseRequest = 'ccrq';


// #pragma mark - Settings file helpers


static bool
_ScreenSaverSettingsPath(BPath& path)
{
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK)
		return false;
	return path.Append("ScreenSaver_settings") == B_OK;
}


static bool
_OwnSettingsPath(BPath& path)
{
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK)
		return false;
	return path.Append("SaverInhibit_settings") == B_OK;
}


static status_t
_LoadScreenSaverSettings(BMessage& message)
{
	BPath path;
	if (!_ScreenSaverSettingsPath(path))
		return B_ERROR;
	BFile file(path.Path(), B_READ_ONLY);
	status_t status = file.InitCheck();
	if (status != B_OK)
		return status;
	return message.Unflatten(&file);
}


// Rewrite the settings on the SAME node (truncate + flatten), like
// ScreenSaverSettings::Save() does. A tmp+rename save would replace
// the node and silently break the ScreenSaverFilter's watch on it.
static status_t
_SaveScreenSaverSettingsInPlace(const BMessage& message)
{
	BPath path;
	if (!_ScreenSaverSettingsPath(path))
		return B_ERROR;
	BFile file(path.Path(), B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	status_t status = file.InitCheck();
	if (status != B_OK)
		return status;
	return const_cast<BMessage&>(message).Flatten(&file);
}


static status_t
_ReadTimeFade(int32* _value)
{
	BMessage settings;
	status_t status = _LoadScreenSaverSettings(settings);
	if (status != B_OK)
		return status;
	return settings.FindInt32("timefade", _value);
}


static status_t
_WriteTimeFade(int32 value)
{
	BMessage settings;
	status_t status = _LoadScreenSaverSettings(settings);
	if (status != B_OK)
		return status;
	if (settings.ReplaceInt32("timefade", value) != B_OK)
		settings.AddInt32("timefade", value);
	return _SaveScreenSaverSettingsInPlace(settings);
}


// #pragma mark - Custom duration window


class CustomMinutesWindow : public BWindow {
public:
	// On OK the window sends a message with what = resultWhat and an
	// int32 field resultField holding minutes * multiplier (so the
	// timed-inhibit dialog reports minutes, the release-delay dialog
	// reports seconds). maxMinutes bounds the accepted input.
	CustomMinutesWindow(BPoint where, const BMessenger& target,
		const char* title, uint32 resultWhat, const char* resultField,
		int32 multiplier, int32 maxMinutes)
		:
		BWindow(BRect(where, where + BPoint(229, 79)), title,
			B_TITLED_WINDOW_LOOK, B_FLOATING_ALL_WINDOW_FEEL,
			B_NOT_RESIZABLE | B_NOT_ZOOMABLE),
		fTarget(target),
		fText(NULL),
		fSeenActivation(false),
		fResultWhat(resultWhat),
		fResultField(resultField),
		fMultiplier(multiplier),
		fMaxMinutes(maxMinutes)
	{
		// NOTE: the feel must be B_FLOATING_ALL_WINDOW_FEEL, like the
		// BrightnessApplet popup: a Deskbar-hosted window with
		// B_FLOATING_APP_WINDOW_FEEL would never be composited.
		BView* background = new BView(Bounds(), "background",
			B_FOLLOW_ALL_SIDES, B_WILL_DRAW);
		background->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		AddChild(background);

		fText = new BTextControl(BRect(10, 10, 220, 30), "minutes",
			"分数:", "", new BMessage(kMsgCustomOK));
		fText->SetDivider(42);
		background->AddChild(fText);

		BButton* cancelButton = new BButton(BRect(78, 46, 143, 69),
			"cancel", "キャンセル", new BMessage(kMsgCustomCancel));
		background->AddChild(cancelButton);

		BButton* okButton = new BButton(BRect(150, 46, 220, 69),
			"ok", "OK", new BMessage(kMsgCustomOK));
		okButton->MakeDefault(true);
		background->AddChild(okButton);

		fText->MakeFocus(true);
	}

	virtual void WindowActivated(bool active)
	{
		BWindow::WindowActivated(active);
		if (active)
			fSeenActivation = true;
		else if (fSeenActivation) {
			// Never quit ourselves: the owning view is the only one
			// allowed to tear this window down (same rule as the
			// BrightnessApplet popup).
			fTarget.SendMessage(kMsgCustomCloseRequest);
		}
	}

	virtual void MessageReceived(BMessage* message)
	{
		switch (message->what) {
			case kMsgCustomOK:
			{
				int32 minutes = atoi(fText->Text());
				if (minutes >= 1 && minutes <= fMaxMinutes) {
					BMessage result(fResultWhat);
					result.AddInt32(fResultField,
						minutes * fMultiplier);
					fTarget.SendMessage(&result);
					fTarget.SendMessage(kMsgCustomCloseRequest);
				}
				break;
			}
			case kMsgCustomCancel:
				fTarget.SendMessage(kMsgCustomCloseRequest);
				break;
			default:
				BWindow::MessageReceived(message);
				break;
		}
	}

private:
	BMessenger	fTarget;
	BTextControl* fText;
	bool		fSeenActivation;
	uint32		fResultWhat;
	const char*	fResultField;
	int32		fMultiplier;
	int32		fMaxMinutes;
};


// #pragma mark - The view


extern "C" _EXPORT BView*
instantiate_deskbar_item(float maxWidth, float maxHeight)
{
	return new SaverInhibitView();
}


SaverInhibitView::SaverInhibitView()
	:
	BView(BRect(0, 0, kIconSize - 1, kIconSize - 1), kDeskbarItemName,
		B_FOLLOW_NONE, B_WILL_DRAW | B_NAVIGABLE),
	fCustomWindow(NULL),
	fDelayWindow(NULL)
{
	_Init();
}


SaverInhibitView::SaverInhibitView(BMessage* archive)
	:
	BView(archive),
	fCustomWindow(NULL),
	fDelayWindow(NULL)
{
	_Init();
}


SaverInhibitView::~SaverInhibitView()
{
	_CloseCustomWindow();
	_CloseDelayWindow();
	_StopTicker();
	// Quit restore is immediate: it never waits out a pending
	// release delay.
	fReleasePending = false;
	if (fInhibiting)
		_StopInhibit();
}


void
SaverInhibitView::_Init()
{
	SetViewUIColor(B_PANEL_BACKGROUND_COLOR);

	fAudioToggleOn = false;
	fReleaseDelaySeconds = 60;
	fTimedActive = false;
	fDeadline = 0;
	fAudioConnected = false;
	fTickCount = 0;
	fInhibiting = false;
	fOriginalTimeFade = 0;
	fReleasePending = false;
	fReleaseDeadline = 0;
	fStartupChecked = false;
	fTickerThread = -1;
	fStopTicker = false;

	_LoadOwnSettings();
}


status_t
SaverInhibitView::Archive(BMessage* into, bool deep) const
{
	status_t status = BView::Archive(into, deep);
	if (status != B_OK)
		return status;

	into->AddString("add_on", "application/x-vnd.SaverInhibit");
	into->AddString("class", "SaverInhibitView");
	return B_OK;
}


BView*
SaverInhibitView::Instantiate(BMessage* archive)
{
	if (!validate_instantiation(archive, "SaverInhibitView"))
		return NULL;
	return new SaverInhibitView(archive);
}


void
SaverInhibitView::AttachedToWindow()
{
	BView::AttachedToWindow();
	_RestoreStaleInhibition();
	_StartTicker();
}


void
SaverInhibitView::DetachedFromWindow()
{
	_StopTicker();
	_CloseCustomWindow();
	_CloseDelayWindow();
	BView::DetachedFromWindow();
}


void
SaverInhibitView::GetPreferredSize(float* _width, float* _height)
{
	*_width = kIconSize;
	*_height = kIconSize;
}


void
SaverInhibitView::Draw(BRect updateRect)
{
	// A crescent moon: a filled disc with an offset disc of the
	// background colour carved out of it. While inhibition is
	// active the moon is drawn in the link colour instead of the
	// panel text colour.
	BRect bounds = Bounds();
	BPoint center(bounds.Width() / 2.0f, bounds.Height() / 2.0f);

	if (fInhibiting)
		SetHighUIColor(B_LINK_TEXT_COLOR);
	else
		SetHighUIColor(B_PANEL_TEXT_COLOR);
	FillEllipse(center, 6.8f, 6.8f);

	SetHighUIColor(B_PANEL_BACKGROUND_COLOR);
	FillEllipse(center + BPoint(3.0f, -2.2f), 5.8f, 5.8f);
}


void
SaverInhibitView::MouseDown(BPoint where)
{
	_ShowMenu(where);
}


void
SaverInhibitView::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case kMsgInhibitTimed:
		{
			int32 minutes = 0;
			if (message->FindInt32("minutes", &minutes) == B_OK
				&& minutes >= 1 && minutes <= 10080) {
				fTimedActive = true;
				fDeadline = system_time() + (bigtime_t)minutes * 60
					* 1000000LL;
				_Reconcile();
			}
			break;
		}
		case kMsgInhibitCancel:
			// Manual cancel is immediate: it drops the timed
			// condition, discards any pending delayed release,
			// and restores right away unless the audio condition
			// is still holding on its own.
			fTimedActive = false;
			fReleasePending = false;
			if (fInhibiting && !(fAudioToggleOn && fAudioConnected))
				_StopInhibit();
			else
				_Reconcile();
			break;

		case kMsgSetReleaseDelay:
		{
			int32 seconds = -1;
			if (message->FindInt32("seconds", &seconds) == B_OK
				&& seconds >= 0 && seconds <= 24 * 3600) {
				fReleaseDelaySeconds = seconds;
				_SaveOwnSettings();
			}
			break;
		}
		case kMsgDelayCustomRequest:
			_OpenDelayWindow();
			break;

		case kMsgAudioToggle:
		{
			bool on;
			if (message->FindBool("on", &on) == B_OK)
				fAudioToggleOn = on;
			else
				fAudioToggleOn = !fAudioToggleOn;
			_SaveOwnSettings();
			if (fAudioToggleOn)
				fAudioConnected = _PollAudioConnected();
			else
				fAudioConnected = false;
			_Reconcile();
			break;
		}
		case kMsgCustomRequest:
			_OpenCustomWindow();
			break;

		case kMsgCustomCloseRequest:
			_CloseCustomWindow();
			_CloseDelayWindow();
			break;

		case kMsgTick:
			_Tick();
			break;

		case kMsgRemoveFromDeskbar:
		{
			BDeskbar deskbar;
			deskbar.RemoveItem(kDeskbarItemName);
			break;
		}
		default:
			BView::MessageReceived(message);
			break;
	}
}


// #pragma mark - Ticker


void
SaverInhibitView::_StartTicker()
{
	if (fTickerThread >= 0)
		return;
	fStopTicker = false;
	fTickerThread = spawn_thread(_TickerThread, "saver inhibit ticker",
		B_NORMAL_PRIORITY, this);
	if (fTickerThread >= 0)
		resume_thread(fTickerThread);
}


void
SaverInhibitView::_StopTicker()
{
	if (fTickerThread < 0)
		return;
	fStopTicker = true;
	status_t result;
	wait_for_thread(fTickerThread, &result);
	fTickerThread = -1;
}


int32
SaverInhibitView::_TickerThread(void* data)
{
	SaverInhibitView* view = (SaverInhibitView*)data;
	while (!view->fStopTicker) {
		// Sleep in slices so shutdown stays prompt.
		for (int i = 0; i < 10 && !view->fStopTicker; i++)
			snooze(100 * 1000);
		if (view->fStopTicker)
			break;
		BMessage tick(kMsgTick);
		BMessenger messenger(view, view->Window());
		messenger.SendMessage(&tick);
	}
	return 0;
}


void
SaverInhibitView::_Tick()
{
	fTickCount++;

	if (fTimedActive && system_time() >= fDeadline)
		fTimedActive = false;

	if (fAudioToggleOn) {
		// Poll the media roster about every 5 seconds.
		if (fTickCount % 5 == 1)
			fAudioConnected = _PollAudioConnected();
	} else
		fAudioConnected = false;

	_Reconcile();

	// A pending delayed release whose conditions stayed dropped
	// completes here. (_Reconcile above has already cancelled the
	// pending state if a condition re-engaged this tick.)
	if (fReleasePending && system_time() >= fReleaseDeadline) {
		fReleasePending = false;
		if (fInhibiting)
			_StopInhibit();
	}
}


// #pragma mark - Inhibit engine


void
SaverInhibitView::_Reconcile()
{
	bool want = fTimedActive || (fAudioToggleOn && fAudioConnected);
	if (want) {
		// A condition is holding (again): any pending delayed
		// release is cancelled.
		fReleasePending = false;
		if (!fInhibiting)
			_StartInhibit();
	} else if (fInhibiting) {
		// Automatic release waits out the release delay. The idle
		// time accumulated during inhibition is already far past
		// the user's timefade, so restoring now would fire the
		// saver instantly; lingering gives the user a fresh grace
		// period instead. The deadline is set once, when the last
		// condition first drops.
		if (fReleaseDelaySeconds <= 0)
			_StopInhibit();
		else if (!fReleasePending) {
			fReleasePending = true;
			fReleaseDeadline = system_time()
				+ (bigtime_t)fReleaseDelaySeconds * 1000000LL;
		}
	}
}


void
SaverInhibitView::_StartInhibit()
{
	int32 current = 0;
	if (_ReadTimeFade(&current) != B_OK)
		return;
	if (current == kInhibitTimeFade) {
		// The override value is already in the file but we are not
		// the ones holding it (our persisted state was lost). Never
		// capture it as the "original" -- that would cement it.
		fprintf(stderr, "SaverInhibit: timefade already at the "
			"inhibit value without state; refusing to capture it\n");
		return;
	}

	fOriginalTimeFade = current;
	fInhibiting = true;
	// Persist BEFORE writing the saver settings: if we die between
	// the two writes, the next instance still knows the original.
	_SaveOwnSettings();
	_WriteTimeFade(kInhibitTimeFade);
	Invalidate();
}


void
SaverInhibitView::_StopInhibit()
{
	_WriteTimeFade(fOriginalTimeFade);
	fInhibiting = false;
	_SaveOwnSettings();
	Invalidate();
}


void
SaverInhibitView::_RestoreStaleInhibition()
{
	if (fStartupChecked)
		return;
	fStartupChecked = true;

	// fInhibiting / fOriginalTimeFade were loaded from our own
	// settings file. At instantiation time we cannot be legitimately
	// holding an override yet, so a persisted "inhibiting" means the
	// previous instance died (crash, kill) while holding it.
	if (!fInhibiting)
		return;

	_WriteTimeFade(fOriginalTimeFade);
	fInhibiting = false;
	_SaveOwnSettings();
}


// #pragma mark - Own settings


void
SaverInhibitView::_LoadOwnSettings()
{
	BPath path;
	if (!_OwnSettingsPath(path))
		return;
	BFile file(path.Path(), B_READ_ONLY);
	if (file.InitCheck() != B_OK)
		return;
	BMessage settings;
	if (settings.Unflatten(&file) != B_OK)
		return;

	settings.FindBool("audio", &fAudioToggleOn);
	settings.FindBool("inhibiting", &fInhibiting);
	settings.FindInt32("originalFade", &fOriginalTimeFade);
	if (settings.FindInt32("releaseDelay", &fReleaseDelaySeconds)
			!= B_OK)
		fReleaseDelaySeconds = 60;
	if (fReleaseDelaySeconds < 0)
		fReleaseDelaySeconds = 0;
}


void
SaverInhibitView::_SaveOwnSettings()
{
	BMessage settings;
	settings.AddBool("audio", fAudioToggleOn);
	settings.AddBool("inhibiting", fInhibiting);
	settings.AddInt32("originalFade", fOriginalTimeFade);
	settings.AddInt32("releaseDelay", fReleaseDelaySeconds);
	if (fInhibiting)
		settings.AddInt64("deadlineReal", real_time_clock());

	BPath path;
	if (!_OwnSettingsPath(path))
		return;
	BFile file(path.Path(), B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	if (file.InitCheck() == B_OK)
		settings.Flatten(&file);
}


// #pragma mark - Audio detection


bool
SaverInhibitView::_PollAudioConnected()
{
	BMediaRoster* roster = BMediaRoster::Roster();
	if (roster == NULL)
		return false;

	media_node output;
	if (roster->GetAudioOutput(&output) != B_OK)
		return false;

	// The physical output is normally fed by the system mixer.
	// Something is "playing" when a producer feeds that mixer (or,
	// in the rare direct topology, feeds the output itself).
	bool active = false;
	media_input inputs[16];
	int32 count = 0;
	if (roster->GetConnectedInputsFor(output, inputs, 16, &count)
			== B_OK) {
		for (int32 i = 0; i < count && !active; i++) {
			// media_source carries only a port; resolve it to the
			// owning node first.
			media_node_id feederID
				= roster->NodeIDFor(inputs[i].source.port);
			if (feederID < 0)
				continue;
			media_node feeder;
			if (roster->GetNodeFor(feederID, &feeder) != B_OK)
				continue;

			// Count only inputs whose source is a LIVE node. The
			// mixer keeps the connection of a producer that died
			// without disconnecting (killed/crashed player) in its
			// list indefinitely; such a corpse's source port no
			// longer resolves to a node. (Observed on the VersaPro:
			// a killed BSoundPlayer left an unresolvable input on
			// the mixer forever.)
			media_input feederInputs[32];
			int32 feederCount = 0;
			if (roster->GetConnectedInputsFor(feeder, feederInputs,
					32, &feederCount) == B_OK) {
				for (int32 j = 0; j < feederCount && !active; j++) {
					media_node_id sourceID = roster->NodeIDFor(
						feederInputs[j].source.port);
					if (sourceID < 0)
						continue;
					media_node source;
					if (roster->GetNodeFor(sourceID, &source)
							== B_OK) {
						active = true;
						roster->ReleaseNode(source);
					}
				}
			}

			// A pure producer (no consumer side) connected straight
			// to the output is itself a playing source. The mixer
			// has a consumer side, so it is not mistaken for one.
			if (!active
				&& (feeder.kind & B_BUFFER_PRODUCER) != 0
				&& (feeder.kind & B_BUFFER_CONSUMER) == 0)
				active = true;

			roster->ReleaseNode(feeder);
		}
	}

	roster->ReleaseNode(output);
	return active;
}


// #pragma mark - Menu and custom window


void
SaverInhibitView::_ShowMenu(BPoint where)
{
	BPopUpMenu* menu = new BPopUpMenu("saver inhibit", false, false);

	BString status;
	if (fInhibiting) {
		status = "停止中";
		bool hasDetail = false;
		if (fReleasePending) {
			int64 remaining = (fReleaseDeadline - system_time())
				/ 1000000LL;
			if (remaining < 0)
				remaining = 0;
			char buffer[32];
			snprintf(buffer, sizeof(buffer), "（解除まで あと %"
				B_PRId64 "秒）", remaining);
			status += buffer;
			hasDetail = true;
		} else if (fTimedActive) {
			int64 remaining = (fDeadline - system_time()) / 1000000LL;
			if (remaining < 0)
				remaining = 0;
			status += "（あと ";
			if (remaining >= 3600) {
				status << (int32)(remaining / 3600) << ":";
				char buffer[8];
				snprintf(buffer, sizeof(buffer), "%02" B_PRId32,
					(int32)((remaining % 3600) / 60));
				status += buffer;
				snprintf(buffer, sizeof(buffer), ":%02" B_PRId32,
					(int32)(remaining % 60));
				status += buffer;
			} else {
				char buffer[16];
				snprintf(buffer, sizeof(buffer), "%" B_PRId32 ":%02"
					B_PRId32, (int32)(remaining / 60),
					(int32)(remaining % 60));
				status += buffer;
			}
			status += "）";
			hasDetail = true;
		}
		if (fAudioToggleOn && fAudioConnected) {
			status += hasDetail ? " + 音声再生中" : "（音声再生中）";
		}
	} else
		status = "停止していません";
	BMenuItem* statusItem = new BMenuItem(status.String(), NULL);
	statusItem->SetEnabled(false);
	menu->AddItem(statusItem);

	if (fInhibiting) {
		menu->AddItem(new BMenuItem("今すぐ解除",
			new BMessage(kMsgInhibitCancel)));
	}
	menu->AddSeparatorItem();

	BMessage* thirty = new BMessage(kMsgInhibitTimed);
	thirty->AddInt32("minutes", 30);
	menu->AddItem(new BMenuItem("30分間止める", thirty));
	BMessage* sixty = new BMessage(kMsgInhibitTimed);
	sixty->AddInt32("minutes", 60);
	menu->AddItem(new BMenuItem("1時間止める", sixty));
	menu->AddItem(new BMenuItem("時間を指定…",
		new BMessage(kMsgCustomRequest)));
	menu->AddSeparatorItem();

	BMenuItem* audioItem = new BMenuItem("音声再生中は止める",
		new BMessage(kMsgAudioToggle));
	audioItem->SetMarked(fAudioToggleOn);
	menu->AddItem(audioItem);

	// Release delay submenu: exactly one preset is marked, or the
	// custom entry when the value matches no preset.
	BMenu* delayMenu = new BMenu("解除遅延");
	static const struct {
		const char* label;
		int32 seconds;
	} kDelayPresets[] = {
		{ "即時", 0 },
		{ "30秒", 30 },
		{ "1分", 60 },
		{ "3分", 180 },
		{ "5分", 300 },
	};
	bool delayIsPreset = false;
	for (size_t i = 0; i < sizeof(kDelayPresets)
			/ sizeof(kDelayPresets[0]); i++) {
		BMessage* message = new BMessage(kMsgSetReleaseDelay);
		message->AddInt32("seconds", kDelayPresets[i].seconds);
		BMenuItem* item = new BMenuItem(kDelayPresets[i].label,
			message);
		if (fReleaseDelaySeconds == kDelayPresets[i].seconds) {
			item->SetMarked(true);
			delayIsPreset = true;
		}
		delayMenu->AddItem(item);
	}
	delayMenu->AddSeparatorItem();
	BMenuItem* delayCustom = new BMenuItem("時間を指定…",
		new BMessage(kMsgDelayCustomRequest));
	delayCustom->SetMarked(!delayIsPreset);
	delayMenu->AddItem(delayCustom);
	delayMenu->SetTargetForItems(this);
	menu->AddItem(delayMenu);
	menu->AddSeparatorItem();

	menu->AddItem(new BMenuItem("Deskbarから削除",
		new BMessage(kMsgRemoveFromDeskbar)));

	menu->SetTargetForItems(this);
	ConvertToScreen(&where);
	// Asynchronous Go: the menu deletes itself when done.
	menu->Go(where, true, true, true);
}


static BPoint
_PopupWhere(BView* view)
{
	BPoint where = view->ConvertToScreen(
		BPoint(view->Bounds().left, view->Bounds().bottom));
	BScreen screen;
	BRect screenFrame = screen.Frame();
	const float kWindowHeight = 80.0f;
	if (where.y > screenFrame.Height() / 2.0f)
		where.y -= kWindowHeight + view->Bounds().Height() + 2.0f;
	else
		where.y += 2.0f;
	if (where.x + 232.0f > screenFrame.Width())
		where.x = screenFrame.Width() - 234.0f;
	if (where.x < 0.0f)
		where.x = 0.0f;
	return where;
}


void
SaverInhibitView::_OpenCustomWindow()
{
	if (fCustomWindow != NULL) {
		if (fCustomWindow->Lock()) {
			fCustomWindow->Activate();
			fCustomWindow->Unlock();
		}
		return;
	}

	BMessenger target(this, Window());
	fCustomWindow = new CustomMinutesWindow(_PopupWhere(this), target,
		"時間を指定", kMsgInhibitTimed, "minutes", 1, 10080);
	fCustomWindow->Show();
}


void
SaverInhibitView::_CloseCustomWindow()
{
	if (fCustomWindow == NULL)
		return;

	if (fCustomWindow->Lock()) {
		fCustomWindow->Quit();
		fCustomWindow = NULL;
	}
}


void
SaverInhibitView::_OpenDelayWindow()
{
	if (fDelayWindow != NULL) {
		if (fDelayWindow->Lock()) {
			fDelayWindow->Activate();
			fDelayWindow->Unlock();
		}
		return;
	}

	BMessenger target(this, Window());
	fDelayWindow = new CustomMinutesWindow(_PopupWhere(this), target,
		"解除遅延を指定", kMsgSetReleaseDelay, "seconds", 60, 1440);
	fDelayWindow->Show();
}


void
SaverInhibitView::_CloseDelayWindow()
{
	if (fDelayWindow == NULL)
		return;

	if (fDelayWindow->Lock()) {
		fDelayWindow->Quit();
		fDelayWindow = NULL;
	}
}
