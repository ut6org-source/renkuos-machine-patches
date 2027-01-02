/*
 * SaverDump — test helper: fully dump a flattened BMessage file
 * (e.g. ~/config/settings/ScreenSaver_settings), recursively,
 * printing every field name, type, count and value.
 *
 *   SaverDump <file> [file...]
 */


#include <stdio.h>
#include <string.h>

#include <File.h>
#include <Message.h>


static void _Indent(int depth)
{
	for (int i = 0; i < depth; i++)
		printf("  ");
}


static void
_DumpMessage(const BMessage& message, int depth)
{
	char* name = NULL;
	type_code type;
	int32 count;
	for (int32 i = 0;
			message.GetInfo(B_ANY_TYPE, i, &name, &type, &count) == B_OK;
			i++) {
		for (int32 j = 0; j < count; j++) {
			_Indent(depth);
			printf("%s", name);
			if (count > 1)
				printf("[%" B_PRId32 "]", j);
			printf(" : ");
			switch (type) {
				case B_STRING_TYPE:
				{
					const char* value = NULL;
					message.FindString(name, j, &value);
					printf("string = \"%s\"\n", value ? value : "(null)");
					break;
				}
				case B_INT32_TYPE:
				{
					int32 value = 0;
					message.FindInt32(name, j, &value);
					printf("int32 = %" B_PRId32 " (0x%" B_PRIx32 ")\n",
						value, value);
					break;
				}
				case B_INT64_TYPE:
				{
					int64 value = 0;
					message.FindInt64(name, j, &value);
					printf("int64 = %" B_PRId64 "\n", value);
					break;
				}
				case B_INT16_TYPE:
				{
					int16 value = 0;
					message.FindInt16(name, j, &value);
					printf("int16 = %d\n", value);
					break;
				}
				case B_INT8_TYPE:
				{
					int8 value = 0;
					message.FindInt8(name, j, &value);
					printf("int8 = %d\n", value);
					break;
				}
				case B_UINT32_TYPE:
				{
					uint32 value = 0;
					message.FindUInt32(name, j, &value);
					printf("uint32 = %" B_PRIu32 "\n", value);
					break;
				}
				case B_UINT64_TYPE:
				{
					uint64 value = 0;
					message.FindUInt64(name, j, &value);
					printf("uint64 = %" B_PRIu64 "\n", value);
					break;
				}
				case B_BOOL_TYPE:
				{
					bool value = false;
					message.FindBool(name, j, &value);
					printf("bool = %s\n", value ? "true" : "false");
					break;
				}
				case B_FLOAT_TYPE:
				{
					float value = 0;
					message.FindFloat(name, j, &value);
					printf("float = %f\n", value);
					break;
				}
				case B_DOUBLE_TYPE:
				{
					double value = 0;
					message.FindDouble(name, j, &value);
					printf("double = %f\n", value);
					break;
				}
				case B_RECT_TYPE:
				{
					BRect rect;
					message.FindRect(name, j, &rect);
					printf("rect = (%f, %f) - (%f, %f)\n", rect.left,
						rect.top, rect.right, rect.bottom);
					break;
				}
				case B_POINT_TYPE:
				{
					BPoint point;
					message.FindPoint(name, j, &point);
					printf("point = (%f, %f)\n", point.x, point.y);
					break;
				}
				case B_MESSAGE_TYPE:
				{
					BMessage sub;
					message.FindMessage(name, j, &sub);
					printf("message {\n");
					_DumpMessage(sub, depth + 1);
					_Indent(depth);
					printf("}\n");
					break;
				}
				default:
				{
					const void* data = NULL;
					ssize_t size = 0;
					message.FindData(name, j, type, &data, &size);
					printf("type 0x%" B_PRIx32 " size %" B_PRIdSSIZE
						" data =", (uint32)type, size);
					const uint8* bytes = (const uint8*)data;
					ssize_t shown = size < 32 ? size : 32;
					for (ssize_t k = 0; k < shown; k++)
						printf(" %02x", bytes ? bytes[k] : 0);
					if (size > shown)
						printf(" ...");
					printf("\n");
					break;
				}
			}
		}
	}
}


int
main(int argc, char** argv)
{
	if (argc < 2) {
		fprintf(stderr, "usage: %s <file> [file...]\n", argv[0]);
		return 1;
	}
	for (int a = 1; a < argc; a++) {
		BFile file(argv[a], B_READ_ONLY);
		status_t status = file.InitCheck();
		if (status != B_OK) {
			fprintf(stderr, "%s: cannot open (%s)\n", argv[a],
				strerror(status));
			return 1;
		}
		BMessage message;
		status = message.Unflatten(&file);
		if (status != B_OK) {
			fprintf(stderr, "%s: cannot unflatten (%s)\n", argv[a],
				strerror(status));
			return 1;
		}
		printf("== %s (what = 0x%" B_PRIx32 ")\n", argv[a],
			(uint32)message.what);
		_DumpMessage(message, 1);
	}
	return 0;
}
