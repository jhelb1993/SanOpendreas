#pragma once

#include "game/scm_objects.h"
#include <stdint.h>

namespace scm {

// SCRIPT in banks.dsbl starts at global bank 147. AudioEvents.txt reserves
// 200 IDs per bank starting at 2000. Speech context IDs use a different table.
struct VoiceClip {
	uint16_t bank = 0, sample = 0;
	static VoiceClip script(int event) {
		if (event < 2000 || event > 45400) return {};
		return {uint16_t(147 + (event-2000)/200), uint16_t(event % 200)};
	}

	// AudioEvents.txt has separate numbers for ScriptSound and SCRIPT samples.
	// Only use known aliases. Stream controls have no corresponding sample.
	static VoiceClip event(int id) {
		switch (id) {
		case 1007: return script(41601);
		case 1008: return script(41602);
		case 1011: return script(4603);
		case 1012: return script(4604);
		case 1013: return script(31806);
		case 1014: return script(31810);
		case 1018: return script(31807);
		case 1025: return script(43001);
		case 1026: return script(43000);
		case 1028: return script(21000);
		case 1029: return script(21002);
		case 1030: return script(21001);
		case 1032: return script(34601);
		case 1079: return script(25602);
		case 1080: return script(25601);
		case 1081: return script(25603);
		case 1082: return script(25604);
		case 1086: return script(33400);
		case 1088: return script(4202);
		case 1089: return script(4200);
		case 1090: return script(4201);
		case 1102: return script(31000);
		case 1103: return script(31001);
		case 1104: return script(36401);
		case 1107: return script(6003);
		case 1108: return script(6801);
		case 1109: return script(6802);
		case 1110: return script(12200);
		case 1111: return script(12201);
		case 1115: return script(17802);
		case 1116: return script(17803);
		case 1117: return script(17807);
		case 1125: return script(36400);
		case 1151: return script(25801);
		case 1152: return script(25800);
		case 1155: return script(9200);
		case 1156: return script(9201);
		case 1170: return script(40406);
		case 1171: return script(40401);
		case 1172: return script(40402);
		case 1176: return script(40408);
		case 1178: return script(40403);
		case 1179: return script(40404);
		case 1180: return script(40407);
		default: return script(id);
		}
	}

	// CAEPedSpeechAudioEntity: first available variant for each speech
	// context used by GFMEET and DEAL. Bank IDs follow the peds.ide voices.
	static VoiceClip speech(int model, int context) {
		struct Speaker { uint16_t model, bank, question, no, yes, altNo = 0, altYes = 0; };
		static constexpr Speaker dates[] = {
			{190, 411, 153, 197, 214}, {191, 417, 163, 202, 215},
			{192, 419, 169, 212, 227}, {193, 418, 143, 189, 203}
		};
		static constexpr Speaker dealers[] = {
			{28, 456, 140, 55, 81, 68, 91}, {29, 621, 128, 39, 64, 52, 75},
			{30, 498, 130, 58, 70, 65, 75}, {254, 439, 137, 49, 53, 50, 55}
		};
		if (model == 0) { // VOICE_PLY_CR
			switch (context) {
			case 249: return {700, 150};
			case 250: return {700, 147};
			case 77: return {700, 89};
			case 78: return {700, 94};
			}
		}
		for (const auto& s : dates) if (model == s.model) {
			if (context == 318) return {s.bank, s.question};
			if (context == 319) return {s.bank, s.no};
			if (context == 320) return {s.bank, s.yes};
		}
		for (const auto& s : dealers) if (model == s.model) {
			if (context == 192) return {s.bank, s.question};
			if (context == 75) return {s.bank, s.no};
			if (context == 79) return {s.bank, s.yes};
			if (context == 76) return {s.bank, s.altNo};
			if (context == 80) return {s.bank, s.altYes};
		}
		return {};
	}
};

struct AudioSource {
	float xyz[3]{};
	Parent parent = Parent::None;
	int handle = 0;
	bool spatial = false;
};

struct MissionVoice {
	// Zero identifies ordinary mission audio and one-shot effects.
	uint16_t speechOp = 0;
	VoiceClip clip{};
	AudioSource source{};
	uint32_t waitMs = 0;
	bool ready = false, requested = false, playing = false;

	bool busy() const { return requested || playing; }
};

struct Conversation {
	struct Node {
		char key[17], answer[2][17];
		int sound[3]; // question, yes, no
		bool scripted, terminal;
	};
	static constexpr int Capacity = 8;
	Node nodes[Capacity]{};
	int actor = 0;
	uint32_t remaining = 0;
	uint8_t count = 0, index = 0, choice = 0;
	bool building = false, enabled = false, nearby = false, captions = true;
	enum Stage : uint8_t { Waiting, Question, Reply, Ending, Done } stage = Waiting;

	bool visible() const { return enabled && nearby && stage != Waiting && stage != Done; }
	bool choosing() const { return visible() && stage == Question; }
	const char* key() const {
		// GFMEET tests the initial node immediately after ENABLE_CONVERSATION.
		if (!count || building || (stage == Waiting && !enabled)) return "";
		const auto& node = nodes[index];
		return stage == Reply || (stage == Done && !node.terminal) ? node.answer[choice] : node.key;
	}
	int speaker() const { return stage == Reply ? 1 : actor; }
	// Bottom-screen touch targets shared by CHud and the DS input adapter.
	static int hit(int x, int y) {
		if (y < 111 || y >= 139) return 0;
		return x >= 10 && x < 125 ? 1 : x >= 131 && x < 246 ? 2 : 0;
	}
};

} // namespace scm
