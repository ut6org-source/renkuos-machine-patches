/*
 * SaverFix — test/repair helper for the screen saver settings.
 *
 *   SaverFix restore <settingsFile> <backupFile>
 *       Copy the daemon-behaviour fields that are NOT the user's
 *       current module/fade choices (windowframe, windowtab,
 *       timeflags, cornernow) from <backupFile> into
 *       <settingsFile>, keeping everything else (modulename,
 *       timefade, module settings, ...) as it currently is.
 *       The file is rewritten IN PLACE (truncate + flatten on the
 *       same node, like ScreenSaverSettings::Save()), never via
 *       rename, so node-monitor watches on the file stay valid.
 *
 *   SaverFix fade <settingsFile> <seconds>
 *       Set only "timefade" in <settingsFile>, in place.
 *
 *   SaverFix module <settingsFile> <moduleName>
 *       Set only "modulename" in <settingsFile>, in place.
 */


#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <File.h>
#include <Message.h>


static status_t
_Load(const char* path, BMessage& message)
{
	BFile file(path, B_READ_ONLY);
	status_t status = file.InitCheck();
	if (status != B_OK)
		return status;
	return message.Unflatten(&file);
}


static status_t
_SaveInPlace(const char* path, BMessage& message)
{
	BFile file(path, B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	status_t status = file.InitCheck();
	if (status != B_OK)
		return status;
	return message.Flatten(&file);
}


static status_t
_CopyField(BMessage& target, const BMessage& source, const char* name)
{
	type_code type;
	int32 count;
	if (source.GetInfo(name, &type, &count) != B_OK)
		return B_NAME_NOT_FOUND;

	target.RemoveName(name);
	for (int32 i = 0; i < count; i++) {
		const void* data = NULL;
		ssize_t size = 0;
		status_t status = source.FindData(name, type, i, &data, &size);
		if (status != B_OK)
			return status;
		status = target.AddData(name, type, data, size);
		if (status != B_OK)
			return status;
	}
	return B_OK;
}


static void
_PrintField(const char* label, const BMessage& message, const char* name)
{
	int32 value;
	if (message.FindInt32(name, &value) == B_OK)
		printf("%s %s = %" B_PRId32 "\n", label, name, value);
	else {
		BRect rect;
		if (message.FindRect(name, &rect) == B_OK)
			printf("%s %s = (%f, %f) - (%f, %f)\n", label, name,
				rect.left, rect.top, rect.right, rect.bottom);
		else
			printf("%s %s = <absent>\n", label, name);
	}
}


int
main(int argc, char** argv)
{
	if (argc >= 2 && strcmp(argv[1], "restore") == 0 && argc == 4) {
		const char* settingsPath = argv[2];
		const char* backupPath = argv[3];
		BMessage settings, backup;
		status_t status = _Load(settingsPath, settings);
		if (status != B_OK) {
			fprintf(stderr, "cannot load %s (%s)\n", settingsPath,
				strerror(status));
			return 1;
		}
		status = _Load(backupPath, backup);
		if (status != B_OK) {
			fprintf(stderr, "cannot load %s (%s)\n", backupPath,
				strerror(status));
			return 1;
		}

		static const char* kFields[] = {
			"windowframe", "windowtab", "timeflags", "cornernow", NULL
		};
		for (int i = 0; kFields[i] != NULL; i++) {
			_PrintField("before:", settings, kFields[i]);
			status = _CopyField(settings, backup, kFields[i]);
			if (status != B_OK) {
				fprintf(stderr, "cannot copy field %s (%s)\n",
					kFields[i], strerror(status));
				return 1;
			}
			_PrintField("after: ", settings, kFields[i]);
		}

		status = _SaveInPlace(settingsPath, settings);
		if (status != B_OK) {
			fprintf(stderr, "cannot save %s (%s)\n", settingsPath,
				strerror(status));
			return 1;
		}
		printf("saved in place: %s\n", settingsPath);
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "fade") == 0 && argc == 4) {
		const char* settingsPath = argv[2];
		int32 seconds = atoi(argv[3]);
		BMessage settings;
		status_t status = _Load(settingsPath, settings);
		if (status != B_OK) {
			fprintf(stderr, "cannot load %s (%s)\n", settingsPath,
				strerror(status));
			return 1;
		}
		if (settings.ReplaceInt32("timefade", seconds) != B_OK)
			settings.AddInt32("timefade", seconds);
		status = _SaveInPlace(settingsPath, settings);
		if (status != B_OK) {
			fprintf(stderr, "cannot save %s (%s)\n", settingsPath,
				strerror(status));
			return 1;
		}
		printf("timefade set to %" B_PRId32 " (in place)\n", seconds);
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "module") == 0 && argc == 4) {
		const char* settingsPath = argv[2];
		const char* moduleName = argv[3];
		BMessage settings;
		status_t status = _Load(settingsPath, settings);
		if (status != B_OK) {
			fprintf(stderr, "cannot load %s (%s)\n", settingsPath,
				strerror(status));
			return 1;
		}
		if (settings.ReplaceString("modulename", moduleName) != B_OK)
			settings.AddString("modulename", moduleName);
		status = _SaveInPlace(settingsPath, settings);
		if (status != B_OK) {
			fprintf(stderr, "cannot save %s (%s)\n", settingsPath,
				strerror(status));
			return 1;
		}
		printf("modulename set to \"%s\" (in place)\n", moduleName);
		return 0;
	}

	fprintf(stderr, "usage: %s restore <settings> <backup> | "
		"fade <settings> <seconds> | module <settings> <name>\n",
		argv[0]);
	return 1;
}
