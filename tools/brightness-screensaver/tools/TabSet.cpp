/*
 * TabSet — test helper: set one top-level int32 field in the
 * screen saver settings file (e.g. "windowtab"), rewritten IN
 * PLACE (truncate + flatten on the same node, never rename), so
 * the input_server filter's node watch stays valid.
 *
 *   TabSet <field> <int32 value>
 *
 * Not part of the deliverable.
 */


#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <File.h>
#include <FindDirectory.h>
#include <Message.h>
#include <Path.h>


int
main(int argc, char** argv)
{
	if (argc < 3) {
		fprintf(stderr, "usage: %s <field> <int32 value>\n", argv[0]);
		return 1;
	}
	const char* field = argv[1];
	int32 value = atoi(argv[2]);

	BPath path;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK
		|| path.Append("ScreenSaver_settings") != B_OK) {
		fprintf(stderr, "cannot find settings file\n");
		return 1;
	}

	BMessage settings;
	{
		BFile file(path.Path(), B_READ_ONLY);
		if (file.InitCheck() != B_OK
			|| settings.Unflatten(&file) != B_OK) {
			fprintf(stderr, "cannot load settings\n");
			return 1;
		}
	}

	if (settings.ReplaceInt32(field, value) != B_OK)
		settings.AddInt32(field, value);

	BFile file(path.Path(), B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	if (file.InitCheck() != B_OK || settings.Flatten(&file) != B_OK) {
		fprintf(stderr, "cannot save settings in place\n");
		return 1;
	}
	printf("%s = %" B_PRId32 " (saved in place)\n", field, value);
	return 0;
}
