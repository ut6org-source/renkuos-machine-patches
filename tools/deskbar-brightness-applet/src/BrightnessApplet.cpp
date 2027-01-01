/*
 * BrightnessApplet.cpp - launcher for the Deskbar brightness applet.
 *
 * Original code. Running the application installs its replicant view
 * into the Deskbar (the same entry point the tree's own applets use);
 * the actual applet lives in BrightnessView. Options:
 *
 *   BrightnessApplet            install the replicant into Deskbar
 *   BrightnessApplet --deskbar  same as above
 *   BrightnessApplet --remove   remove the replicant from Deskbar
 */

#include <stdio.h>
#include <string.h>

#include <Application.h>
#include <Deskbar.h>
#include <Entry.h>
#include <Path.h>

#include "BrightnessView.h"


class BrightnessAppletApp : public BApplication {
public:
	BrightnessAppletApp()
		:
		BApplication("application/x-vnd.BrightnessApplet")
	{
	}
};


static status_t
InstallInDeskbar(const char* argv0)
{
	BDeskbar deskbar;
	if (!deskbar.IsRunning()) {
		fprintf(stderr, "Deskbar is not running.\n");
		return B_ERROR;
	}
	if (deskbar.HasItem(kDeskbarItemName)) {
		printf("%s is already installed in Deskbar.\n", kDeskbarItemName);
		return B_OK;
	}

	BEntry entry(argv0, true);
	entry_ref ref;
	if (entry.GetRef(&ref) != B_OK) {
		fprintf(stderr, "Could not resolve the application path.\n");
		return B_ERROR;
	}

	status_t status = deskbar.AddItem(&ref);
	if (status == B_OK)
		printf("%s installed in Deskbar.\n", kDeskbarItemName);
	else
		fprintf(stderr, "Could not install in Deskbar: %s\n",
			strerror(status));
	return status;
}


static status_t
RemoveFromDeskbar()
{
	BDeskbar deskbar;
	if (!deskbar.HasItem(kDeskbarItemName)) {
		printf("%s is not installed in Deskbar.\n", kDeskbarItemName);
		return B_OK;
	}
	return deskbar.RemoveItem(kDeskbarItemName);
}


int
main(int argc, char** argv)
{
	status_t status = B_OK;

	if (argc > 1 && strcmp(argv[1], "--remove") == 0) {
		status = RemoveFromDeskbar();
		return status == B_OK ? 0 : 1;
	}

	if (argc > 1 && strcmp(argv[1], "--help") == 0) {
		printf("Usage: %s [--deskbar | --remove]\n"
			"Installs (or removes) a brightness control replicant\n"
			"in the Deskbar tray.\n", argv[0]);
		return 0;
	}

	BrightnessAppletApp app;
	status = InstallInDeskbar(argv[0]);
	return status == B_OK ? 0 : 1;
}
