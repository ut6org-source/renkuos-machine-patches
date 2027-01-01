/*
 * BrightnessSaver — a screen saver module that turns the backlight
 * (mostly) off while the saver is running.
 *
 * Original code, written for the renkuos-machine-patches collection
 * as a supplementary tool. Distributed under the MIT License.
 */

#ifndef BRIGHTNESS_SAVER_H
#define BRIGHTNESS_SAVER_H


#include <ScreenSaver.h>


class BrightnessSaver : public BScreenSaver {
public:
								BrightnessSaver(BMessage* archive,
									image_id id);

	virtual	status_t			StartSaver(BView* view, bool preview);
	virtual	void				StopSaver();

	virtual	void				Draw(BView* view, int32 frame);

	virtual	void				StartConfig(BView* configView);

private:
			float				fSavedBrightness;
			bool				fBrightnessSaved;
};


#endif	// BRIGHTNESS_SAVER_H
