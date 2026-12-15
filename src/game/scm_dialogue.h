#pragma once

#include "game/scm_objects.h"
#include <stdint.h>

namespace scm {

// SCRIPT in banks.dsbl starts at global bank 147. AudioEvents.txt reserves
// 200 IDs per bank starting at 2000. Speech context IDs use a different table.
struct VoiceClip {
	uint16_t bank = 0, sample = 0;
	// CAEAudioUtility::GetBankAndSoundFromScriptSlotAudioEvent.
	// Whole banks are addressed by later sound events, never sample zero.
	static constexpr uint16_t WholeBank=0xffff;
	bool whole() const { return sample==WholeBank; }
	static VoiceClip mission(int id) {
		static constexpr uint16_t banks[] = {
			352,310,296,291,242,291,222,209,291,167,
			163,160,265,304,158,291,291,292,171,198,
			226,293,319,345,351,266,183,153,298,339
		};
		if (id>=1800 && id<=1829) return {banks[id-1800],WholeBank};
		return event(id);
	}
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
		case 1010: return script(4600);
		case 1011: return script(4603);
		case 1012: return script(4604);
		case 1013: return script(31806);
		case 1014: return script(31810);
		case 1015: return script(31800);
		case 1016: return script(31808);
		case 1017: return script(31803);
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
		case 1087: return script(4203);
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
		case 1113: return script(17800);
		case 1115: return script(17802);
		case 1116: return script(17803);
		case 1117: return script(17807);
		case 1118: return script(17801);
		case 1120: return script(31200);
		case 1121: return script(31201);
		case 1122: return script(31202);
		case 1123: return script(31204);
		case 1124: return script(31205);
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
	static VoiceClip speech(int model, int context, uint32_t seed=0) {
		// CAEPedSpeechAudioEntityLUTs, SPC_FA shop voices. Sample zero is valid.
		if (context>=322 && context<=333) {
			static constexpr uint8_t models[]={156,176,180,205,211,179,177,167,217,155};
			static constexpr uint16_t banks[]={412,413,414,422,423,424,425,426,427,428};
			struct Range { uint8_t first,last; };
			static constexpr Range samples[12][10]={
				{{255,255},{255,255},{255,255},{0, 2},{255,255},{0, 7},{255,255},{0, 3},{255,255},{0, 4}}, // BOUGHT_ENOUGH
				{{0, 7},{0, 7},{0, 9},{3, 9},{0, 4},{8, 17},{0, 8},{4, 11},{255,255},{5, 14}}, // GIVE_PRODUCT
				{{8, 9},{8, 9},{10, 16},{14, 15},{10, 11},{18, 19},{9, 10},{16, 17},{3, 4},{255,255}}, // NO_MONEY
				{{255,255},{255,255},{255,255},{16, 18},{255,255},{255,255},{255,255},{18, 22},{255,255},{20, 26}}, // PLAYER_SICK
				{{255,255},{255,255},{17, 24},{255,255},{255,255},{255,255},{255,255},{255,255},{255,255},{255,255}}, // REMOVE_TATTOO
				{{255,255},{255,255},{255,255},{19, 22},{12, 15},{255,255},{255,255},{23, 26},{5, 9},{27, 31}}, // SHOP_CLOSED
				{{255,255},{255,255},{255,255},{255,255},{16, 19},{255,255},{255,255},{255,255},{10, 13},{255,255}}, // SHOW_CHANGINGROOM
				{{14, 19},{15, 22},{255,255},{255,255},{255,255},{34, 52},{15, 21},{255,255},{255,255},{255,255}}, // SHOP_CHAT
				{{23, 28},{26, 32},{30, 39},{255,255},{255,255},{255,255},{25, 31},{255,255},{255,255},{255,255}}, // TAKE_A_SEAT
				{{29, 32},{33, 36},{40, 49},{26, 29},{22, 26},{56, 59},{32, 35},{255,255},{16, 18},{255,255}}, // THANKS_FOR_CUSTOM
				{{255,255},{255,255},{255,255},{255,255},{27, 34},{255,255},{255,255},{255,255},{19, 24},{255,255}}, // WELCOME_TO_SHOP
				{{33, 40},{37, 45},{50, 59},{30, 33},{255,255},{60, 74},{36, 45},{29, 37},{255,255},{32, 41}}, // WHAT_WANT
			};
			for (unsigned i=0;i<10;++i) if (models[i]==model) {
				const auto r=samples[context-322][i];
				if (r.first!=255) return {banks[i],uint16_t(r.first+seed%(r.last-r.first+1))};
			}
			return {};
		}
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
			if (context==83 && model==254) return {s.bank,uint16_t(56+seed%4)};
			if (context==84) {
				const uint16_t first=model==28 ? 106 : model==29 ? 87 : model==30 ? 81 : 60;
				const unsigned count=model==28 ? 5 : model==29 ? 11 : model==30 ? 12 : 6;
				return {s.bank,uint16_t(first+seed%count)};
			}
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

// CAEScriptAudioEntity::AddAudioEvent. Frontend confirmations are audible
// independently of listener distance. Positional effects keep their emitter.
struct ScriptEvent {
	static int track(int id) {
		// Positive starts, negative stops the corresponding ambience track.
		switch (id) {
		case 1062: return 153; case 1063: return -153;
		case 1068: return 150; case 1069: return -150;
		case 1076: return 141; case 1077: return -141;
		case 1097: return 145; case 1098: return -145;
		case 1142: return 160; case 1143: return -160;
		case 1181: return 172; case 1182: return -172;
		case 1183: return 149; case 1184: return -149;
		case 1185: return 142; case 1186: return -142;
		case 1187: return 161; case 1188: return -161;
		default: return 0;
		}
	}
	static int stops(int id) {
		switch (id) {
		case 1006: case 1008: case 1034: case 1036: case 1082:
		case 1109: case 1129: case 1154: case 1162: case 1166: return id-1;
		case 1088: return 1089;
		default: return 0;
		}
	}
	static bool loop(int id) {
		return id==1005 || id==1007 || id==1033 || id==1035 || id==1089 ||
		       id==1108 || id==1128 || id==1153 || id==1161 || id==1165;
	}
	static float speed(int id) {
		switch (id) {
		case 1053: case 1055: return .841f;
		case 1075: case 1165: case 1174: return .79f;
		case 1137: return 1.12f;
		case 1139: return 1.26f;
		case 1173: return .67f;
		default: return 1.f;
		}
	}
	static VoiceClip clip(int id) {
		switch (id) {
		case 1005: return VoiceClip::script(6001);
		case 1007: return VoiceClip::script(41600);
		case 1008: return {}; // stop the slide
		case 1009: case 1140: return {39,20};
		case 1033: return {310,0};
		case 1035: case 1153: case 1165: return {51,0};
		case 1036: case 1154: case 1166: return {51,2};
		case 1039: return {143,65};
		case 1052: case 1053: case 1054: case 1055: return {59,27};
		case 1056: return {59,6};
		case 1057: return {59,12};
		case 1058: case 1137: case 1138: case 1139: case 1149: return {59,18};
		case 1083: return {60,6};
		case 1084: return {60,0};
		case 1085: return {60,2};
		case 1095: case 1141: return {39,65};
		case 1105: return VoiceClip::script(6002);
		case 1108: return VoiceClip::script(6800);
		case 1128: return VoiceClip::script(42800);
		case 1129: return VoiceClip::script(42803);
		case 1130: return {143,58};
		case 1131: return {39,33};
		case 1132: return {143,45};
		case 1133: return {59,9};
		case 1134: return {143,28};
		case 1135: return {143,34};
		case 1136: return {143,82};
		case 1144: return {39,67};
		case 1145: return {39,19};
		case 1158: return VoiceClip::script(31203);
		case 1161: return VoiceClip::script(42801);
		case 1164: return VoiceClip::script(3200);
		case 1167: return VoiceClip::script(5200);
		case 1168: case 1169: return VoiceClip::script(32200+id-1168);
		case 1173: case 1174: case 1175: return VoiceClip::script(40405);
		case 1177: return VoiceClip::script(40400);
		}
		static constexpr uint8_t dual[]={8,0,2,1,5,4,3,7,6,9,10};
		static constexpr uint8_t gogo[]={5,2,3,0,0,6,0,1,4};
		static constexpr uint8_t bee[]={6,4,2,5,1,1,0,0,3};
		if (id>=1041 && id<=1051) return {209,dual[id-1041]};
		if (id>=1059 && id<=1067 && !track(id)) return {222,gogo[id-1059]};
		if (id>=1070 && id<=1078 && !track(id)) return {163,bee[id-1070]};
		return VoiceClip::event(id);
	}
};

struct MissionVoice {
	// Zero identifies ordinary mission audio and one-shot effects.
	uint16_t speechOp = 0, event = 0;
	uint8_t bankSlot = 0;
	VoiceClip clip{};
	AudioSource source{};
	uint32_t waitMs = 0;
	bool ready = false, requested = false, playing = false, unavailable = false, ended = false;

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
