/*
 * BrightnessView.cpp - Deskbar replicant view for the brightness applet.
 *
 * Original code. Structure follows the conventions used by the Deskbar
 * applets shipped in the Haiku/RenkuOS tree (an exported
 * instantiate_deskbar_item() plus a BView subclass), but the code here
 * is written from scratch for this applet.
 */

#include "BrightnessView.h"

#include <math.h>
#include <stdio.h>

#include <Alert.h>
#include <Deskbar.h>
#include <MenuItem.h>
#include <Message.h>
#include <Messenger.h>
#include <OS.h>
#include <PopUpMenu.h>
#include <Screen.h>
#include <Slider.h>
#include <StringView.h>
#include <Window.h>


const char* kDeskbarItemName = "BrightnessApplet";

static const uint32 kMsgRemoveFromDeskbar = 'rmvd';
static const uint32 kMsgSliderChanged = 'slch';
static const uint32 kMsgPopupCloseRequest = 'clsp';

static const float kIconSize = 16.0f;
static const float kWheelStep = 0.05f;
static const float kMinimumLevel = 0.05f;


// #pragma mark - Popup window


class BrightnessPopupWindow : public BWindow {
public:
	BrightnessPopupWindow(BPoint where, BRect iconFrame, bool supported,
			float value, const BMessenger& owner)
		:
		BWindow(BRect(where, where + BPoint(189, 44)), "Brightness",
			B_BORDERED_WINDOW_LOOK, B_FLOATING_ALL_WINDOW_FEEL,
			B_NOT_RESIZABLE | B_NOT_ZOOMABLE),
		fOwner(owner),
		fIconFrame(iconFrame),
		fBackground(NULL),
		fSlider(NULL),
		fLabel(NULL),
		fSeenActivation(false),
		fWatcherThread(-1),
		fStopWatcher(false)
	{
		// NOTE: the feel must be B_FLOATING_ALL_WINDOW_FEEL. A popup
		// hosted by Deskbar with B_FLOATING_APP_WINDOW_FEEL is only
		// composited while Deskbar is the active application, which
		// effectively never happens for a tray click -- the window then
		// exists (correct frame, not hidden) but is never displayed.
		// Deskbar's own tray popup (CalendarMenuWindow) uses
		// B_FLOATING_ALL_WINDOW_FEEL for the same reason.
		fBackground = new BView(Bounds(), "background",
			B_FOLLOW_ALL_SIDES, B_WILL_DRAW);
		fBackground->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		AddChild(fBackground);

		if (supported) {
			fSlider = new BSlider(BRect(8, 4, 181, 24), "slider",
				NULL, new BMessage(kMsgSliderChanged), 0, 100,
				B_HORIZONTAL);
			fSlider->SetValue((int32)(value * 100.0f + 0.5f));
			fSlider->SetModificationMessage(new BMessage(kMsgSliderChanged));
			fBackground->AddChild(fSlider);

			fLabel = new BStringView(BRect(8, 26, 181, 42), "label", "");
			fLabel->SetAlignment(B_ALIGN_CENTER);
			fBackground->AddChild(fLabel);
			_UpdateLabel();
		} else {
			fLabel = new BStringView(BRect(8, 12, 181, 30), "label",
				"Brightness is not supported.");
			fLabel->SetAlignment(B_ALIGN_CENTER);
			fBackground->AddChild(fLabel);
		}
	}

	virtual void Show()
	{
		BWindow::Show();

		// Start the outside-press watcher (see _WatcherThread).
		fStopWatcher = false;
		fWatcherThread = spawn_thread(_WatcherThread,
			"brightness watcher", B_NORMAL_PRIORITY, this);
		if (fWatcherThread >= 0)
			resume_thread(fWatcherThread);
	}

	virtual void Quit()
	{
		// Stop the watcher before tearing anything down. The watcher
		// checks fStopWatcher first and only ever holds the window
		// lock briefly (LockWithTimeout), so waiting for it here --
		// possibly with the lock already held by our caller -- cannot
		// deadlock.
		if (fWatcherThread >= 0) {
			fStopWatcher = true;
			status_t result;
			wait_for_thread(fWatcherThread, &result);
			fWatcherThread = -1;
		}
		BWindow::Quit();
	}

	virtual void MessageReceived(BMessage* message)
	{
		if (message->what == kMsgSliderChanged && fSlider != NULL) {
			float value = fSlider->Value() / 100.0f;
			BScreen screen;
			screen.SetBrightness(value);
			_UpdateLabel();
			return;
		}
		BWindow::MessageReceived(message);
	}

	virtual void WindowActivated(bool active)
	{
		BWindow::WindowActivated(active);
		if (active) {
			fSeenActivation = true;
			return;
		}
		// Close on deactivation, but only once the popup has actually
		// been activated. A traced click-through on the VersaPro
		// (2027-01-01) showed the real sequence is Show() ->
		// WindowActivated(true) -> WindowActivated(false) on the first
		// genuine outside click: no spurious deactivation arrives at
		// open time, so an unconditional "ignore the first close"
		// guard (the earlier CalendarMenuWindow-style approach) eats
		// the genuine close and, the window already being inactive,
		// no second deactivation ever follows. Gating on the seen
		// activation covers a hypothetical pre-activation deactivation
		// without ever eating a real one: activation changes are
		// delivered in order, so a deactivation that follows a real
		// activation is always genuine.
		//
		// The popup never quits itself. It asks the owning view to
		// close it, so BrightnessView stays the sole owner of the
		// popup's lifetime (a self-quit would leave the view's fPopup
		// pointing at freed memory).
		if (fSeenActivation) {
			BMessage message(kMsgPopupCloseRequest);
			fOwner.SendMessage(&message);
		}
	}

private:
	static status_t _WatcherThread(void* data)
	{
		BrightnessPopupWindow* window
			= static_cast<BrightnessPopupWindow*>(data);

		// Close the popup on the first mouse press that lands outside
		// both the popup and the tray icon, no matter which
		// application receives the press. WindowActivated alone
		// cannot do this: the popup is hosted by Deskbar, so a click
		// on the Deskbar itself -- the same application -- never
		// deactivates it, and the popup stayed open. (Deskbar's own
		// popups only ever close via activation, so there is no
		// in-tree pattern to copy for this; polling the global mouse
		// state while the popup is open is the standard approach.)
		//
		// Two presses must not close the popup:
		// - The click that opened it. The watcher arms only once
		//   every button has been released, so the opening click --
		//   whose button is still down when the popup appears -- is
		//   never seen as an outside press. This waits for a state
		//   instead of eating an event, so no genuine press can be
		//   swallowed the way the earlier first-close guard did.
		// - A press that starts inside the popup. That is a slider
		//   drag; it must not close the popup even if the pointer
		//   leaves the frame while the button is held.
		// A press on the tray icon is also left alone: the view's
		// own MouseDown handles it as a toggle.
		bool armed = false;
		bool pressStartedInside = false;

		while (!window->fStopWatcher) {
			BPoint point;
			uint32 buttons = 0;
			BRect frame;
			if (window->LockWithTimeout(20000) == B_OK) {
				window->fBackground->GetMouse(&point, &buttons, false);
				window->fBackground->ConvertToScreen(&point);
				frame = window->Frame();
				window->Unlock();
			} else {
				snooze(25000);
				continue;
			}

			if (buttons == 0) {
				armed = true;
				pressStartedInside = false;
			} else if (!pressStartedInside) {
				if (frame.Contains(point)
					|| window->fIconFrame.Contains(point)) {
					pressStartedInside = true;
				} else if (armed) {
					BMessage message(kMsgPopupCloseRequest);
					window->fOwner.SendMessage(&message);
					break;
				}
			}
			snooze(25000);
		}
		return 0;
	}

	void _UpdateLabel()
	{
		char text[16];
		snprintf(text, sizeof(text), "%d%%", (int)fSlider->Value());
		fLabel->SetText(text);
	}

	BMessenger	fOwner;
	BRect		fIconFrame;
	BView*		fBackground;
	BSlider*	fSlider;
	BStringView* fLabel;
	bool		fSeenActivation;
	thread_id	fWatcherThread;
	volatile bool fStopWatcher;
};


// #pragma mark - Replicant view


extern "C" _EXPORT BView*
instantiate_deskbar_item(float maxWidth, float maxHeight)
{
	return new BrightnessView();
}


BrightnessView::BrightnessView()
	:
	BView(BRect(0, 0, kIconSize - 1, kIconSize - 1), kDeskbarItemName,
		B_FOLLOW_NONE, B_WILL_DRAW | B_NAVIGABLE),
	fPopup(NULL),
	fSupported(false),
	fLastValue(1.0f)
{
	SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
}


BrightnessView::BrightnessView(BMessage* archive)
	:
	BView(archive),
	fPopup(NULL),
	fSupported(false),
	fLastValue(1.0f)
{
	SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
}


BrightnessView::~BrightnessView()
{
	_ClosePopup();
}


status_t
BrightnessView::Archive(BMessage* into, bool deep) const
{
	status_t status = BView::Archive(into, deep);
	if (status != B_OK)
		return status;

	into->AddString("add_on", "application/x-vnd.BrightnessApplet");
	into->AddString("class", "BrightnessView");
	return B_OK;
}


BView*
BrightnessView::Instantiate(BMessage* archive)
{
	if (!validate_instantiation(archive, "BrightnessView"))
		return NULL;
	return new BrightnessView(archive);
}


void
BrightnessView::AttachedToWindow()
{
	BView::AttachedToWindow();
	_ReadBrightness(&fLastValue);
}


void
BrightnessView::GetPreferredSize(float* _width, float* _height)
{
	*_width = kIconSize;
	*_height = kIconSize;
}


void
BrightnessView::Draw(BRect updateRect)
{
	// A simple sun: a circle with eight rays.
	BRect bounds = Bounds();
	BPoint center(bounds.Width() / 2.0f, bounds.Height() / 2.0f);

	if (fSupported)
		SetHighUIColor(B_PANEL_TEXT_COLOR);
	else
		SetHighUIColor(B_PANEL_TEXT_COLOR, B_DISABLED_LABEL_TINT);

	SetPenSize(1.3f);
	StrokeEllipse(center, 3.2f, 3.2f);

	for (int i = 0; i < 8; i++) {
		float angle = i * (M_PI / 4.0f);
		BPoint inner(center.x + cosf(angle) * 5.2f,
			center.y + sinf(angle) * 5.2f);
		BPoint outer(center.x + cosf(angle) * 7.3f,
			center.y + sinf(angle) * 7.3f);
		StrokeLine(inner, outer, B_SOLID_HIGH);
	}
}


void
BrightnessView::MouseDown(BPoint where)
{
	BMessage* message = Window()->CurrentMessage();
	int32 buttons = 0;
	if (message != NULL)
		message->FindInt32("buttons", &buttons);

	if ((buttons & B_SECONDARY_MOUSE_BUTTON) != 0) {
		_ShowContextMenu(where);
		return;
	}

	if (fPopup != NULL)
		_ClosePopup();
	else
		_OpenPopup();
}


void
BrightnessView::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case B_MOUSE_WHEEL_CHANGED:
		{
			float deltaY = 0.0f;
			if (message->FindFloat("be:wheel_delta_y", &deltaY) == B_OK
				&& deltaY != 0.0f) {
				// Wheel up (negative delta) brightens, down dims.
				_AdjustBy(deltaY < 0.0f ? kWheelStep : -kWheelStep);
			}
			break;
		}
		case kMsgPopupCloseRequest:
		{
			// The popup asked to be closed (it deactivated after
			// having been active). Teardown happens here, in the
			// owner, never inside the popup itself.
			_ClosePopup();
			break;
		}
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


// #pragma mark - Private helpers


bool
BrightnessView::_ReadBrightness(float* _value)
{
	BScreen screen;
	float value = 0.0f;
	status_t status = screen.GetBrightness(&value);
	fSupported = (status == B_OK);
	if (fSupported && _value != NULL)
		*_value = value;
	return fSupported;
}


void
BrightnessView::_AdjustBy(float delta)
{
	float value;
	if (!_ReadBrightness(&value))
		return;

	value += delta;
	if (value < kMinimumLevel)
		value = kMinimumLevel;
	if (value > 1.0f)
		value = 1.0f;

	BScreen screen;
	if (screen.SetBrightness(value) == B_OK) {
		fLastValue = value;
		Invalidate();
	}
}


void
BrightnessView::_OpenPopup()
{
	float value = fLastValue;
	_ReadBrightness(&value);
	fLastValue = value;

	// The popup's outside-press watcher needs the icon's screen
	// frame so it can leave presses on the icon to our own toggle.
	BRect iconFrame = ConvertToScreen(Bounds());

	BPoint where = ConvertToScreen(BPoint(Bounds().left, Bounds().bottom));
	BScreen screen;
	BRect screenFrame = screen.Frame();
	float popupHeight = 45.0f;
	if (where.y > screenFrame.Height() / 2.0f)
		where.y -= popupHeight + Bounds().Height() + 2.0f;
	else
		where.y += 2.0f;
	if (where.x + 190.0f > screenFrame.Width())
		where.x = screenFrame.Width() - 192.0f;
	if (where.x < 0.0f)
		where.x = 0.0f;

	BMessenger owner(this, Window());
	fPopup = new BrightnessPopupWindow(where, iconFrame, fSupported,
		value, owner);
	fPopup->Show();
}


void
BrightnessView::_ClosePopup()
{
	if (fPopup == NULL)
		return;

	if (fPopup->Lock()) {
		fPopup->Quit();
		fPopup = NULL;
	}
}


void
BrightnessView::_ShowContextMenu(BPoint where)
{
	BPopUpMenu* menu = new BPopUpMenu("brightness", false, false);
	menu->AddItem(new BMenuItem("Remove from Deskbar",
		new BMessage(kMsgRemoveFromDeskbar)));

	ConvertToScreen(&where);
	menu->Go(where, true, true, true);
}
