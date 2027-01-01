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
#include <PopUpMenu.h>
#include <Screen.h>
#include <Slider.h>
#include <StringView.h>
#include <Window.h>


const char* kDeskbarItemName = "BrightnessApplet";

static const uint32 kMsgRemoveFromDeskbar = 'rmvd';
static const uint32 kMsgSliderChanged = 'slch';

static const float kIconSize = 16.0f;
static const float kWheelStep = 0.05f;
static const float kMinimumLevel = 0.05f;


// #pragma mark - Popup window


class BrightnessPopupWindow : public BWindow {
public:
	BrightnessPopupWindow(BPoint where, bool supported, float value)
		:
		BWindow(BRect(where, where + BPoint(189, 44)), "Brightness",
			B_BORDERED_WINDOW_LOOK, B_FLOATING_ALL_WINDOW_FEEL,
			B_NOT_RESIZABLE | B_NOT_ZOOMABLE),
		fSuppressFirstClose(true)
	{
		// NOTE: the feel must be B_FLOATING_ALL_WINDOW_FEEL. A popup
		// hosted by Deskbar with B_FLOATING_APP_WINDOW_FEEL is only
		// composited while Deskbar is the active application, which
		// effectively never happens for a tray click -- the window then
		// exists (correct frame, not hidden) but is never displayed.
		// Deskbar's own tray popup (CalendarMenuWindow) uses
		// B_FLOATING_ALL_WINDOW_FEEL for the same reason.
		BView* background = new BView(Bounds(), "background",
			B_FOLLOW_ALL_SIDES, B_WILL_DRAW);
		background->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		AddChild(background);

		if (supported) {
			fSlider = new BSlider(BRect(8, 4, 181, 24), "slider",
				NULL, new BMessage(kMsgSliderChanged), 0, 100,
				B_HORIZONTAL);
			fSlider->SetValue((int32)(value * 100.0f + 0.5f));
			fSlider->SetModificationMessage(new BMessage(kMsgSliderChanged));
			background->AddChild(fSlider);

			fLabel = new BStringView(BRect(8, 26, 181, 42), "label", "");
			fLabel->SetAlignment(B_ALIGN_CENTER);
			background->AddChild(fLabel);
			_UpdateLabel();
		} else {
			fSlider = NULL;
			fLabel = new BStringView(BRect(8, 12, 181, 30), "label",
				"Brightness is not supported.");
			fLabel->SetAlignment(B_ALIGN_CENTER);
			background->AddChild(fLabel);
		}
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
		if (!active) {
			// The click sequence that opened the popup produces a
			// spurious first deactivation; ignore exactly one, like
			// Deskbar's own CalendarMenuWindow does.
			if (fSuppressFirstClose) {
				fSuppressFirstClose = false;
				return;
			}
			PostMessage(B_QUIT_REQUESTED);
		}
	}

private:
	void _UpdateLabel()
	{
		char text[16];
		snprintf(text, sizeof(text), "%d%%", (int)fSlider->Value());
		fLabel->SetText(text);
	}

	BSlider*	fSlider;
	BStringView* fLabel;
	bool		fSuppressFirstClose;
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

	fPopup = new BrightnessPopupWindow(where, fSupported, value);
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
