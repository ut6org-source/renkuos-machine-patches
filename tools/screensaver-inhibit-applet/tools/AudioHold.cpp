/*
 * AudioHold — verification helper for SaverInhibit (test tool, not
 * part of the applet).
 *
 * Holds a real media connection: a BSoundPlayer streaming silence
 * into the system mixer, for as long as the process runs. It makes
 * no audible sound. Kill the process to drop the connection.
 *
 *   AudioHold        (runs until killed)
 */


#include <stdio.h>
#include <string.h>

#include <Application.h>
#include <SoundPlayer.h>


static void
_FillSilence(void* cookie, void* buffer, size_t size,
	const media_raw_audio_format& format)
{
	memset(buffer, 0, size);
}


int
main(int argc, char** argv)
{
	BApplication app("application/x-vnd.AudioHold");

	BSoundPlayer player("AudioHold", _FillSilence);
	if (player.InitCheck() != B_OK) {
		fprintf(stderr, "AudioHold: could not create the sound "
			"player (no audio output?)\n");
		return 1;
	}
	player.Start();
	player.SetHasData(true);

	printf("AudioHold: connected and streaming (silence)\n");
	fflush(stdout);

	app.Run();
	return 0;
}
