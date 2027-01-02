/*
 * MediaProbe — diagnostic for the audio-connection detection used
 * by SaverInhibit (test tool, not part of the applet).
 *
 * Prints the topology around the audio output: who feeds it, and
 * for each feeder, how many connected inputs it has and who they
 * belong to. Run it with and without something playing to see what
 * actually changes.
 */


#include <stdio.h>
#include <string.h>

#include <Application.h>
#include <MediaDefs.h>
#include <MediaNode.h>
#include <MediaRoster.h>


static const char*
_NodeName(BMediaRoster* roster, const media_node& node)
{
	static char buffer[B_MEDIA_NAME_LENGTH];
	live_node_info info;
	if (roster->GetLiveNodeInfo(node, &info) == B_OK) {
		strncpy(buffer, info.name, sizeof(buffer) - 1);
		buffer[sizeof(buffer) - 1] = '\0';
	} else
		snprintf(buffer, sizeof(buffer), "?");
	return buffer;
}


int
main(int argc, char** argv)
{
	BApplication app("application/x-vnd.MediaProbe");
	BMediaRoster* roster = BMediaRoster::Roster();
	if (roster == NULL) {
		fprintf(stderr, "no media roster\n");
		return 1;
	}

	media_node output;
	if (roster->GetAudioOutput(&output) != B_OK) {
		fprintf(stderr, "no audio output\n");
		return 1;
	}
	printf("audio output: node %" B_PRId32 " kind=0x%" B_PRIx32
		" name=%s\n", output.node, output.kind,
		_NodeName(roster, output));

	media_input inputs[16];
	int32 count = 0;
	status_t status = roster->GetConnectedInputsFor(output, inputs,
		16, &count);
	printf("connected inputs of the output: %" B_PRId32 " (%s)\n",
		count, strerror(status));
	for (int32 i = 0; i < count; i++) {
		media_node_id feederID
			= roster->NodeIDFor(inputs[i].source.port);
		media_node feeder;
		if (feederID < 0
			|| roster->GetNodeFor(feederID, &feeder) != B_OK) {
			printf("  input %" B_PRId32 ": source port %" B_PRId32
				" -> <unresolvable>\n", i, inputs[i].source.port);
			continue;
		}
		printf("  input %" B_PRId32 ": feeder node %" B_PRId32
			" kind=0x%" B_PRIx32 " name=%s\n", i, feeder.node,
			feeder.kind, _NodeName(roster, feeder));

		media_input feederInputs[32];
		int32 feederCount = 0;
		status = roster->GetConnectedInputsFor(feeder, feederInputs,
			32, &feederCount);
		printf("    connected inputs of the feeder: %" B_PRId32
			" (%s)\n", feederCount, strerror(status));
		for (int32 j = 0; j < feederCount; j++) {
			media_node_id sourceID = roster->NodeIDFor(
				feederInputs[j].source.port);
			media_node source;
			if (sourceID >= 0
				&& roster->GetNodeFor(sourceID, &source) == B_OK) {
				printf("      from node %" B_PRId32 " kind=0x%"
					B_PRIx32 " name=%s\n", source.node, source.kind,
					_NodeName(roster, source));
				roster->ReleaseNode(source);
			} else {
				printf("      from port %" B_PRId32
					" <unresolvable>\n", feederInputs[j].source.port);
			}
		}
		roster->ReleaseNode(feeder);
	}

	roster->ReleaseNode(output);
	return 0;
}
