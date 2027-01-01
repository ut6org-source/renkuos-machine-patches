/*
 * SaverSettings — test helper: inspect or edit the user's screen
 * saver settings file (~/config/settings/ScreenSaver_settings,
 * a flattened BMessage) using only the public API.
 *
 *   SaverSettings show
 *       Print the active module name and the blank time.
 *   SaverSettings set <moduleName> <blankSeconds>
 *       Set the active module and the blank ("fade") time.
 *       The input_server screen saver filter watches this file and
 *       reloads it automatically.
 *
 * Field names ("modulename", "timefade", ...) are the ones
 * ScreenSaverSettings (src/kits/screensaver) reads and writes.
 * Back up the settings file before using "set" in a test.
 */


#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <Directory.h>
#include <File.h>
#include <FindDirectory.h>
#include <Message.h>
#include <Path.h>
#include <String.h>


static bool
_SettingsPath(BPath& path)
{
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK)
		return false;
	return path.Append("ScreenSaver_settings") == B_OK;
}


static status_t
_Load(BMessage& message, BPath& path)
{
	if (!_SettingsPath(path))
		return B_ERROR;
	BFile file(path.Path(), B_READ_ONLY);
	status_t status = file.InitCheck();
	if (status != B_OK)
		return status;
	return message.Unflatten(&file);
}


static status_t
_Save(BMessage& message, const BPath& path)
{
	BString temp(path.Path());
	temp << ".tmp";
	BFile file(temp.String(), B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	status_t status = file.InitCheck();
	if (status != B_OK)
		return status;
	status = message.Flatten(&file);
	if (status != B_OK)
		return status;
	file.Unset();
	return rename(temp.String(), path.Path()) == 0 ? B_OK : B_ERROR;
}


static void
_Show(const BMessage& message)
{
	const char* module = "";
	message.FindString("modulename", &module);
	int32 fade = -1;
	message.FindInt32("timefade", &fade);
	int32 flags = 0;
	message.FindInt32("timeflags", &flags);
	printf("modulename=%s timefade=%" B_PRId32 " timeflags=0x%" B_PRIx32
		"\n", module, fade, flags);
}


int
main(int argc, char** argv)
{
	BMessage message;
	BPath path;
	status_t status = _Load(message, path);
	if (status != B_OK) {
		fprintf(stderr, "cannot load settings (%s)\n",
			strerror(status));
		return 1;
	}

	if (argc >= 2 && strcmp(argv[1], "show") == 0) {
		_Show(message);
		return 0;
	}

	if (argc >= 4 && strcmp(argv[1], "set") == 0) {
		const char* module = argv[2];
		int32 seconds = atoi(argv[3]);
		if (message.ReplaceString("modulename", module) != B_OK)
			message.AddString("modulename", module);
		if (message.ReplaceInt32("timefade", seconds) != B_OK)
			message.AddInt32("timefade", seconds);
		status = _Save(message, path);
		if (status != B_OK) {
			fprintf(stderr, "cannot save settings (%s)\n",
				strerror(status));
			return 1;
		}
		_Show(message);
		return 0;
	}

	fprintf(stderr, "usage: %s show | set <module> <seconds>\n",
		argv[0]);
	return 1;
}
