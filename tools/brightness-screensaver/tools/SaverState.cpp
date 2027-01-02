/*
 * SaverState — test helper: inspect or edit one module's state
 * message ("modulesettings_<name>") inside the screen saver
 * settings file, using only the public API.
 *
 *   SaverState show <moduleName>
 *   SaverState set  <moduleName> <field>=<int32> [...]
 *
 * The settings file is rewritten IN PLACE (truncate + flatten on
 * the same node, like ScreenSaverSettings::Save()), never via
 * rename, so the input_server filter's node watch stays valid.
 * (SaverSettings' "set" uses tmp+rename and must not be used for
 * the live settings file — see the BUILD-LOG entry of 2027-01-02.)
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
_SaveInPlace(BMessage& message, const BPath& path)
{
	BFile file(path.Path(), B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	status_t status = file.InitCheck();
	if (status != B_OK)
		return status;
	return message.Flatten(&file);
}


int
main(int argc, char** argv)
{
	if (argc < 3) {
		fprintf(stderr, "usage: %s show <module> | "
			"set <module> <field>=<int32> [...]\n", argv[0]);
		return 1;
	}
	const char* command = argv[1];
	const char* module = argv[2];

	BString stateName("modulesettings_");
	stateName << module;

	BMessage settings;
	BPath path;
	status_t status = _Load(settings, path);
	if (status != B_OK) {
		fprintf(stderr, "cannot load settings (%s)\n", strerror(status));
		return 1;
	}

	BMessage state;
	bool haveState = settings.FindMessage(stateName.String(), &state)
		== B_OK;

	if (strcmp(command, "show") == 0) {
		if (!haveState) {
			printf("%s: <no state>\n", stateName.String());
			return 0;
		}
		state.PrintToStream();
		return 0;
	}

	if (strcmp(command, "set") == 0) {
		if (!haveState)
			state.what = 0;
		for (int i = 3; i < argc; i++) {
			const char* equals = strchr(argv[i], '=');
			if (equals == NULL) {
				fprintf(stderr, "bad assignment: %s\n", argv[i]);
				return 1;
			}
			BString field(argv[i], (int32)(equals - argv[i]));
			int32 value = atoi(equals + 1);
			if (state.ReplaceInt32(field.String(), value) != B_OK)
				state.AddInt32(field.String(), value);
			printf("%s = %" B_PRId32 "\n", field.String(), value);
		}
		settings.RemoveName(stateName.String());
		status = settings.AddMessage(stateName.String(), &state);
		if (status == B_OK)
			status = _SaveInPlace(settings, path);
		if (status != B_OK) {
			fprintf(stderr, "cannot save settings (%s)\n",
				strerror(status));
			return 1;
		}
		printf("saved in place\n");
		return 0;
	}

	fprintf(stderr, "unknown command: %s\n", command);
	return 1;
}
