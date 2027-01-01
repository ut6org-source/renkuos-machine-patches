/*
 * BrightnessView.h - Deskbar replicant view for the brightness applet.
 *
 * Original code, written for the RenkuOS machine-patches collection.
 * The view draws a small sun icon in the Deskbar tray. A click opens a
 * popup window with a slider bound to BScreen brightness; the mouse
 * wheel over the icon steps the brightness up or down.
 */
#ifndef BRIGHTNESS_VIEW_H
#define BRIGHTNESS_VIEW_H

#include <View.h>

class BMessage;
class BWindow;

extern const char* kDeskbarItemName;


class BrightnessView : public BView {
public:
								BrightnessView();
								BrightnessView(BMessage* archive);
	virtual						~BrightnessView();

	// BView hooks
	virtual	void				AttachedToWindow();
	virtual	void				Draw(BRect updateRect);
	virtual	void				MouseDown(BPoint where);
	virtual	void				MessageReceived(BMessage* message);
	virtual	void				GetPreferredSize(float* _width, float* _height);

	// Replicant archiving
	virtual	status_t			Archive(BMessage* into, bool deep = true) const;
	static	BView*				Instantiate(BMessage* archive);

private:
			void				_OpenPopup();
			void				_ClosePopup();
			void				_ShowContextMenu(BPoint where);
			void				_AdjustBy(float delta);
			bool				_ReadBrightness(float* _value);

			BWindow*			fPopup;
			bool				fSupported;
			float				fLastValue;
};

#endif // BRIGHTNESS_VIEW_H
