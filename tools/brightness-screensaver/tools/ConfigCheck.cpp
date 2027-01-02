/*
 * ConfigCheck — test helper: host a screen saver module's real
 * StartConfig() view in a window of a given size (the size the
 * ScreenSaver preferences actually grants the module), then dump
 * every descendant view's frame in config-view coordinates and
 * flag any view that extends beyond the config view's bounds.
 *
 *   ConfigCheck <modulePath> <width> <height>
 *
 * The module is instantiated with the settings archive currently
 * stored in the user's ScreenSaver_settings file (if any), so the
 * control values match the real preferences.
 *
 * Not part of the deliverable.
 */


#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <Application.h>
#include <File.h>
#include <FindDirectory.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <Message.h>
#include <Path.h>
#include <ScreenSaver.h>
#include <Slider.h>
#include <StringView.h>
#include <TextView.h>
#include <View.h>
#include <Window.h>


typedef BScreenSaver* (*InstantiateFunc)(BMessage*, image_id);


static const char*
_ClassOf(BView* view)
{
	if (dynamic_cast<BSlider*>(view) != NULL)
		return "BSlider";
	if (dynamic_cast<BMenuField*>(view) != NULL)
		return "BMenuField";
	if (dynamic_cast<BStringView*>(view) != NULL)
		return "BStringView";
	if (dynamic_cast<BTextView*>(view) != NULL)
		return "BTextView";
	return "BView";
}


static int32 gOverflowCount = 0;


static void
_DumpTree(BView* view, BPoint origin, BRect container, int depth)
{
	for (int32 i = 0; i < view->CountChildren(); i++) {
		BView* child = view->ChildAt(i);
		BRect frame = child->Frame();
		frame.OffsetBy(origin);
		bool overflow = frame.right > container.right + 0.5f
			|| frame.bottom > container.bottom + 0.5f
			|| frame.left < container.left - 0.5f
			|| frame.top < container.top - 0.5f;
		if (overflow)
			gOverflowCount++;
		BString extra;
		if (BControl* control = dynamic_cast<BControl*>(child))
			extra << (control->IsEnabled() ? " enabled" : " DISABLED");
		if (BMenuField* field = dynamic_cast<BMenuField*>(child)) {
			BMenuItem* marked = field->Menu() != NULL
				? field->Menu()->FindMarked() : NULL;
			extra << " marked=" << (marked != NULL ? marked->Label()
				: "(none)");
		}
		printf("%*s%-12s name=%-24s frame=(%.0f,%.0f)-(%.0f,%.0f) %s%s\n",
			depth * 2, "", _ClassOf(child),
			child->Name() != NULL ? child->Name() : "(null)",
			frame.left, frame.top, frame.right, frame.bottom,
			overflow ? "OVERFLOW" : "", extra.String());
		_DumpTree(child, frame.LeftTop(), container, depth + 1);
	}
}


int
main(int argc, char** argv)
{
	if (argc < 4) {
		fprintf(stderr, "usage: %s <modulePath> <width> <height>\n",
			argv[0]);
		return 1;
	}
	const char* modulePath = argv[1];
	float width = atof(argv[2]);
	float height = atof(argv[3]);

	BApplication app("application/x-vnd.BrightnessSaver-configcheck");

	// The settings archive the module would get from the prefs /
	// blanker: the stored "modulesettings_<name>" message.
	BMessage archive;
	{
		BPath path;
		if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) == B_OK
			&& path.Append("ScreenSaver_settings") == B_OK) {
			BFile file(path.Path(), B_READ_ONLY);
			BMessage settings;
			if (file.InitCheck() == B_OK
				&& settings.Unflatten(&file) == B_OK) {
				BString field("modulesettings_");
				BPath moduleLeaf(modulePath);
				field << moduleLeaf.Leaf();
				settings.FindMessage(field.String(), &archive);
			}
		}
	}

	image_id image = load_add_on(modulePath);
	if (image < 0) {
		fprintf(stderr, "cannot load %s\n", modulePath);
		return 1;
	}
	InstantiateFunc instantiate = NULL;
	if (get_image_symbol(image, "instantiate_screen_saver",
			B_SYMBOL_TYPE_TEXT, (void**)&instantiate) != B_OK
		|| instantiate == NULL) {
		fprintf(stderr, "no instantiate_screen_saver\n");
		return 1;
	}
	BScreenSaver* saver = instantiate(&archive, image);
	if (saver == NULL) {
		fprintf(stderr, "instantiate failed\n");
		return 1;
	}

	BWindow* window = new BWindow(BRect(60, 60, 60 + width - 1,
		60 + height - 1), "ConfigCheck", B_TITLED_WINDOW, 0);
	BView* configView = new BView(BRect(0, 0, width - 1, height - 1),
		"SettingsView", B_FOLLOW_ALL, B_WILL_DRAW);
	configView->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	window->AddChild(configView);

	saver->StartConfig(configView);
	window->Show();
	snooze(700000);
		// let the layout settle and the first draw happen

	if (window->Lock()) {
		printf("config view bounds: (0,0)-(%.0f,%.0f)\n", width - 1,
			height - 1);
		_DumpTree(configView, BPoint(0, 0), configView->Bounds(), 0);
		printf("overflow count: %" B_PRId32 "\n", gOverflowCount);
		fflush(stdout);
		window->Unlock();
	}

	// Skip the add-on teardown: with no BApplication message loop
	// running, deleting the saver / unloading can block; the dump
	// above is all we need from this process.
	exit(0);
}
