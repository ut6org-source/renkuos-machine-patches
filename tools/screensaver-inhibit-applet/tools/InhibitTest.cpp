/*
 * InhibitTest — verification harness for SaverInhibit (test tool,
 * not part of the applet).
 *
 * Hosts a real SaverInhibitView in a small window inside a normal
 * BApplication and drives it with the same messages its Deskbar
 * menu sends, so the engine (settings rewrites, media polling,
 * restore paths) can be exercised from a shell script:
 *
 *   InhibitTest [--audio-on|--audio-off] [--timed <minutes>]
 *               [--delay <sec>] [--print-every <sec>]
 *               [--cancel-at <sec>] [--kill-at <sec>] [--wait <sec>]
 *
 * --delay sets the applet's release delay (seconds) together with
 * the other start actions. --print-every prints the timefade every
 * N seconds until --wait elapses (for watching a delayed release).
 *
 * Actions are applied about 1 second after start (once the view is
 * attached); --cancel-at / --kill-at are absolute seconds from
 * start. --kill-at terminates the process with SIGKILL to simulate
 * a crash (no destructor runs). Without it the app quits normally
 * at --wait, which exercises the destructor restore path.
 * The current timefade is printed at every step.
 */


#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <Application.h>
#include <File.h>
#include <FindDirectory.h>
#include <Message.h>
#include <Messenger.h>
#include <Path.h>
#include <Window.h>

#include "SaverInhibitView.h"


struct Plan {
	SaverInhibitView*	view;
	BWindow*			window;
	bigtime_t			start;
	int32				audio;		// 0 = leave, 1 = on, 2 = off
	int32				audioOffAt;	// seconds, -1 = none
	int32				audioOnAt;	// seconds, -1 = none
	int32				timed;		// minutes, -1 = none
	int32				delay;		// seconds, -1 = none
	int32				printEvery;	// seconds, 0 = off
	int32				cancelAt;	// seconds, -1 = none
	int32				killAt;		// seconds, -1 = none
	int32				wait;		// seconds
};


static void
_Log(Plan* plan, const char* what)
{
	printf("[%6.1fs] %s\n",
		(system_time() - plan->start) / 1000000.0, what);
	fflush(stdout);
}


static void
_PrintTimeFade(Plan* plan)
{
	BPath path;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK
		|| path.Append("ScreenSaver_settings") != B_OK) {
		_Log(plan, "timefade: <no settings path>");
		return;
	}
	BFile file(path.Path(), B_READ_ONLY);
	BMessage settings;
	int32 fade = -1;
	const char* module = "?";
	if (file.InitCheck() == B_OK && settings.Unflatten(&file) == B_OK) {
		settings.FindInt32("timefade", &fade);
		settings.FindString("modulename", &module);
	}
	char buffer[128];
	snprintf(buffer, sizeof(buffer), "timefade=%" B_PRId32 " module=%s",
		fade, module);
	_Log(plan, buffer);
}


static void
_SleepUntil(Plan* plan, int32 seconds)
{
	bigtime_t target = plan->start + (bigtime_t)seconds * 1000000LL;
	bigtime_t now;
	while ((now = system_time()) < target)
		snooze(target - now);
}


static void
_Send(Plan* plan, BMessage& message)
{
	BMessenger messenger(plan->view, plan->window);
	messenger.SendMessage(&message);
}


static int32
_PlanThread(void* data)
{
	Plan* plan = (Plan*)data;

	_SleepUntil(plan, 1);
	if (plan->delay >= 0) {
		BMessage delay(kMsgSetReleaseDelay);
		delay.AddInt32("seconds", plan->delay);
		_Send(plan, delay);
		char buffer[64];
		snprintf(buffer, sizeof(buffer), "sent release delay %"
			B_PRId32 " s", plan->delay);
		_Log(plan, buffer);
	}
	if (plan->audio != 0) {
		BMessage toggle(kMsgAudioToggle);
		toggle.AddBool("on", plan->audio == 1);
		_Send(plan, toggle);
		_Log(plan, plan->audio == 1 ? "sent audio toggle ON"
			: "sent audio toggle OFF");
	}
	if (plan->timed > 0) {
		BMessage timed(kMsgInhibitTimed);
		timed.AddInt32("minutes", plan->timed);
		_Send(plan, timed);
		char buffer[64];
		snprintf(buffer, sizeof(buffer), "sent timed inhibit %"
			B_PRId32 " min", plan->timed);
		_Log(plan, buffer);
	}
	snooze(300 * 1000);
	_PrintTimeFade(plan);

	if (plan->audioOffAt > 0) {
		_SleepUntil(plan, plan->audioOffAt);
		BMessage toggle(kMsgAudioToggle);
		toggle.AddBool("on", false);
		_Send(plan, toggle);
		_Log(plan, "sent audio toggle OFF (scheduled)");
		snooze(300 * 1000);
		_PrintTimeFade(plan);
	}

	if (plan->audioOnAt > 0) {
		_SleepUntil(plan, plan->audioOnAt);
		BMessage toggle(kMsgAudioToggle);
		toggle.AddBool("on", true);
		_Send(plan, toggle);
		_Log(plan, "sent audio toggle ON (scheduled)");
		snooze(300 * 1000);
		_PrintTimeFade(plan);
	}

	if (plan->cancelAt > 0) {
		_SleepUntil(plan, plan->cancelAt);
		BMessage cancel(kMsgInhibitCancel);
		_Send(plan, cancel);
		_Log(plan, "sent cancel");
		snooze(300 * 1000);
		_PrintTimeFade(plan);
	}

	if (plan->killAt > 0) {
		_SleepUntil(plan, plan->killAt);
		_Log(plan, "killing self with SIGKILL (simulated crash)");
		raise(SIGKILL);
	}

	if (plan->printEvery > 0) {
		int32 t = (int32)((system_time() - plan->start) / 1000000LL)
			+ plan->printEvery;
		while (t < plan->wait) {
			_SleepUntil(plan, t);
			_PrintTimeFade(plan);
			t += plan->printEvery;
		}
	}

	_SleepUntil(plan, plan->wait);
	_PrintTimeFade(plan);
	_Log(plan, "quitting normally");
	be_app_messenger.SendMessage(B_QUIT_REQUESTED);
	return 0;
}


int
main(int argc, char** argv)
{
	Plan plan;
	plan.audio = 0;
	plan.audioOffAt = -1;
	plan.audioOnAt = -1;
	plan.timed = -1;
	plan.delay = -1;
	plan.printEvery = 0;
	plan.cancelAt = -1;
	plan.killAt = -1;
	plan.wait = 10;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--audio-on") == 0)
			plan.audio = 1;
		else if (strcmp(argv[i], "--audio-off") == 0)
			plan.audio = 2;
		else if (strcmp(argv[i], "--audio-off-at") == 0 && i + 1 < argc)
			plan.audioOffAt = atoi(argv[++i]);
		else if (strcmp(argv[i], "--audio-on-at") == 0 && i + 1 < argc)
			plan.audioOnAt = atoi(argv[++i]);
		else if (strcmp(argv[i], "--timed") == 0 && i + 1 < argc)
			plan.timed = atoi(argv[++i]);
		else if (strcmp(argv[i], "--delay") == 0 && i + 1 < argc)
			plan.delay = atoi(argv[++i]);
		else if (strcmp(argv[i], "--print-every") == 0 && i + 1 < argc)
			plan.printEvery = atoi(argv[++i]);
		else if (strcmp(argv[i], "--cancel-at") == 0 && i + 1 < argc)
			plan.cancelAt = atoi(argv[++i]);
		else if (strcmp(argv[i], "--kill-at") == 0 && i + 1 < argc)
			plan.killAt = atoi(argv[++i]);
		else if (strcmp(argv[i], "--wait") == 0 && i + 1 < argc)
			plan.wait = atoi(argv[++i]);
		else {
			fprintf(stderr, "usage: %s [--audio-on|--audio-off] "
				"[--audio-off-at <sec>] [--audio-on-at <sec>] "
				"[--timed <minutes>] [--delay <sec>] "
				"[--print-every <sec>] [--cancel-at <sec>] "
				"[--kill-at <sec>] [--wait <sec>]\n", argv[0]);
			return 1;
		}
	}

	BApplication app("application/x-vnd.InhibitTest");
	plan.start = system_time();

	BWindow* window = new BWindow(BRect(20, 20, 35, 35), "InhibitTest",
		B_TITLED_WINDOW_LOOK, B_NORMAL_WINDOW_FEEL,
		B_NOT_RESIZABLE | B_NOT_ZOOMABLE);
	SaverInhibitView* view = new SaverInhibitView();
	window->AddChild(view);
	window->Show();

	plan.view = view;
	plan.window = window;

	thread_id thread = spawn_thread(_PlanThread, "inhibit test plan",
		B_NORMAL_PRIORITY, &plan);
	resume_thread(thread);

	app.Run();

	_Log(&plan, "exited");
	_PrintTimeFade(&plan);
	return 0;
}
