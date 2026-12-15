// Native post-pass over the converted DWLD and DSPK files. No original
// assets are modified. Geometry is in the same fixed point as world.cpp.
#include "platform/nds/assets/ds_formats.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;
using namespace ds;
using Bytes = std::vector<uint8_t>;
using Vec = std::array<int32_t, 3>;
using Mat = std::array<int32_t, 12>;

static void check(bool ok) {
	if (!ok) throw std::runtime_error("invalid converted asset");
}
struct Data {
	const uint8_t *p;
	size_t n;
	template <class T> const T *get(size_t off, size_t count = 1) const {
		check(off <= n && count <= (n - off) / sizeof(T) && off % alignof(T) == 0);
		return reinterpret_cast<const T *>(p + off);
	}
	Data slice(size_t off, size_t size) const { return {get<uint8_t>(off, size), size}; }
};
static Bytes readFile(const fs::path &path) {
	Bytes bytes(fs::file_size(path));
	std::ifstream file(path, std::ios::binary);
	if (!file.read(reinterpret_cast<char *>(bytes.data()), bytes.size()))
		throw std::runtime_error(path.string());
	return bytes;
}
template <size_t N> static std::string name(const char (&s)[N]) {
	std::string v(s, std::find(s, s + N, 0));
	for (char &c : v)
		if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
	return v;
}
struct Pack {
	Bytes bytes;
	Data data;
	const PackHeader *header;
	const PackEntry *entries;
	explicit Pack(const fs::path &path)
		: bytes(readFile(path)), data{bytes.data(), bytes.size()}, header(data.get<PackHeader>(0)),
		  entries(data.get<PackEntry>(sizeof(PackHeader), header->count)) {
		check(header->magic == DS_FOURCC('D', 'S', 'P', 'K'));
	}
	Data find(const std::string &key) const {
		const auto hash = fnv1a(key.c_str());
		auto end = entries + header->count;
		auto e =
			std::lower_bound(entries, end, hash, [](const PackEntry &a, uint32_t b) { return a.hash < b; });
		for (; e != end && e->hash == hash; ++e) {
			auto text = data.get<char>(size_t(header->namesOffset) + e->nameOffset, key.size() + 1);
			if (!std::memcmp(text, key.c_str(), key.size() + 1)) return data.slice(e->offset, e->size);
		}
		return {};
	}
};
struct World {
	Data data;
	const WorldHeader &h;
	const WorldModel *models;
	const WorldTxd *txds;
	Pack exterior, interior;
	World(Data d, const fs::path &root)
		: data(d), h(*d.get<WorldHeader>(0)), models(d.get<WorldModel>(h.modelsOffset, h.numModels)),
		  txds(d.get<WorldTxd>(h.modelsOffset + sizeof(WorldModel) * h.numModels, h.numTxds)),
		  exterior(root / "models/gta3.dspk"), interior(root / "models/gta_int.dspk") {
		check(h.magic == DS_FOURCC('D', 'W', 'L', 'D') && (h.version == 6 || h.version == 7));
	}
	GxTexture texture(int id, const std::string &key) const {
		for (int depth = 0; depth < 4 && id >= 0 && id < h.numTxds; ++depth, id = txds[id].parent) {
			auto d = (txds[id].pad ? interior : exterior).find(name(txds[id].name) + ".txd");
			if (!d.n) continue;
			auto h = d.get<TxdHeader>(0);
			check(h->magic == DS_FOURCC('D', 'T', 'X', 'D'));
			auto e = d.get<TxdEntry>(sizeof(*h), h->count);
			for (int i = 0; i < h->count; ++i)
				if (name(e[i].name) == key) {
					auto t = d.get<TexHeader>(e[i].offset);
					check(t->magic == DS_FOURCC('D', 'T', 'E', 'X') && key.size() < 32);
					GxTexture out{{}, t->width, t->height};
					std::memcpy(out.name, key.data(), key.size());
					return out;
				}
		}
		return {};
	}
};

static Mat matrix(const ModelFrame *frames, int count, int index) {
	Mat m{4096, 0, 0, 0, 4096, 0, 0, 0, 4096};
	for (int depth = 0; depth < count && index >= 0 && index < count; ++depth) {
		const auto &f = frames[index];
		for (int j = 0; j < 12; j += 3) {
			Vec v{m[j], m[j + 1], m[j + 2]};
			for (int k = 0; k < 3; ++k) {
				int64_t sum = 0;
				for (int l = 0; l < 3; ++l)
					sum += int64_t(v[l]) * f.rot[3 * l + k];
				m[j + k] = (sum >> 12) + (j == 9 ? f.pos[k] : 0);
			}
		}
		index = f.parent;
	}
	return m;
}
struct Mesh {
	const GeometryHeader *h;
	const GeometryMaterial *materials;
	const int16_t *pos, *uv = nullptr;
	const uint16_t *colors = nullptr, *indices;
	std::vector<Vec> points;
	explicit Mesh(Data data, size_t off) {
		h = data.get<GeometryHeader>(off);
		check(h->numVerts && h->posExp >= -30 && h->posExp <= 16 && !(h->vflags & VF_BONE));
		off += sizeof(*h);
		materials = data.get<GeometryMaterial>(off, h->numMaterials);
		off += h->numMaterials * sizeof(GeometryMaterial);
		size_t n = h->numVerts;
		pos = data.get<int16_t>(off, 3 * n);
		off += (6 * n + 3) & ~size_t(3);
		if (h->vflags & VF_UV) {
			uv = data.get<int16_t>(off, 2 * n);
			off += 4 * n;
		}
		if (h->vflags & VF_NORMAL) off += 4 * n;
		if (h->vflags & VF_COLOR) {
			colors = data.get<uint16_t>(off, n);
			off += (2 * n + 3) & ~size_t(3);
		}
		indices = data.get<uint16_t>(off, h->numIndices);
	}
	void transform(const Mat &m, Vec &lo, Vec &hi) {
		for (int j = 0; j < h->numVerts; ++j) {
			Vec p{}, out{};
			for (int k = 0; k < 3; ++k) {
				int v = pos[3 * j + k], e = h->posExp;
				p[k] = h->offset[k] + (e >= 0 ? int64_t(v) * (1 << e) : v >> -e);
			}
			for (int k = 0; k < 3; ++k) {
				int64_t sum = 0;
				for (int l = 0; l < 3; ++l)
					sum += int64_t(p[l]) * m[3 * l + k];
				out[k] = (sum >> 12) + m[9 + k];
				check(std::abs(int64_t(out[k])) < (1 << 23));
				lo[k] = std::min(lo[k], out[k]);
				hi[k] = std::max(hi[k], out[k]);
			}
			points.push_back(out);
		}
	}
};

struct List {
	std::vector<uint32_t> words{0};
	std::vector<GxPatch> patches;
	std::vector<GxTexture> textures;
	GxModel info{};
	unsigned slot = 4, header = 0;
	int lastColor = -1, lastTex = -2, lastAlpha = -1;
	Vec prev{};
	bool first = true;
	uint16_t cmd(unsigned op, uint32_t word) {
		if (slot == 4) {
			header = words.size();
			words.push_back(0);
			slot = 0;
		}
		words[header] |= op << (slot++ * 8);
		words.push_back(word);
		return uint16_t(words.size() - 1);
	}
	static uint32_t pair(int a, int b) { return uint16_t(a) | (uint32_t(uint16_t(b)) << 16); }
	void vertex(Vec v) {
		for (int &x : v)
			x >>= info.scale;
		const auto [x, y, z] = v;
		const auto [a, b, c] = prev;
		if (!first && c == z)
			cmd(0x25, pair(x, y));
		else if (!first && b == y)
			cmd(0x26, pair(x, z));
		else if (!first && a == x)
			cmd(0x27, pair(y, z));
		else if (!first && !((x | y | z) & 63))
			cmd(0x24, (uint16_t(x) >> 6) | ((uint16_t(y) >> 6) << 10) | ((uint16_t(z) >> 6) << 20));
		else if (!first && unsigned(x - a + 512) < 1024 && unsigned(y - b + 512) < 1024 &&
				 unsigned(z - c + 512) < 1024)
			cmd(0x28, ((x - a) & 1023) | (((y - b) & 1023) << 10) | (((z - c) & 1023) << 20));
		else {
			cmd(0x23, pair(x, y));
			words.push_back(uint16_t(z));
		}
		first = false;
		prev = v;
	}
	void shade(int a, int b) {
		int col = 0;
		for (int k : {0, 5, 10})
			col |= ((((a >> k) & 31) * (((b >> k) & 31) + 1)) >> 5) << k;
		if (col != lastColor) {
			cmd(0x30, uint32_t(col) << 16);
			cmd(0x21, 511 << 10);
			lastColor = col;
		}
	}
	int texture(const std::string &key) const {
		for (size_t i = 0; i < textures.size(); ++i)
			if (key == textures[i].name) return int(i);
		return -1;
	}
	void material(const Mesh &g, const GeometryMaterial &mat);
};

// Rotate triangles cyclically to preserve winding. Shared vertices must
// have the same texture repeat origin on both sides of the edge.
struct Face {
	Vec id;
	int u = 0, v = 0;
	int third(int a, int b) const {
		for (int j = 0; j < 3; ++j)
			if (id[j] == a && id[(j + 1) % 3] == b) return id[(j + 2) % 3];
		return -1;
	}
};
void List::material(const Mesh &g, const GeometryMaterial &mat) {
	int tex = texture(name(mat.texture));
	int alpha = mat.alpha >= 248 ? 31 : (mat.alpha >> 3) | 1;
	if (alpha != lastAlpha) {
		cmd(0x29, (alpha << 16) | 0x8081);
		lastAlpha = alpha;
	}
	if (tex != lastTex) {
		auto word = cmd(0x2a, 0);
		if (tex >= 0) {
			patches.push_back({word, uint8_t(tex), 0});
			patches.push_back({cmd(0x2b, 0), uint8_t(tex), 1});
		}
		lastTex = tex;
	}
	const bool uv = tex >= 0 && g.uv;
	int w = uv ? textures[tex].width : 0, h = uv ? textures[tex].height : 0;
	auto coord = [&](int vertex, int axis) {
		return int(
			(int64_t(g.uv[vertex * 2 + axis]) * (axis ? h : w) * (1 << std::clamp<int>(g.h->uvExp, 0, 12))) >>
			8);
	};
	auto emit = [&](const Face &f, int v) {
		if (uv) cmd(0x22, pair(std::min(32767, coord(v, 0) - f.u), std::min(32767, coord(v, 1) - f.v)));
		shade(g.colors ? g.colors[v] : 32767, mat.color);
		vertex(g.points[v]);
	};
	check(uint64_t(mat.firstIndex) + mat.numIndices <= g.h->numIndices);
	std::vector<Face> faces;
	for (unsigned i = 0; i + 2 < mat.numIndices; i += 3) {
		Face f{};
		for (int j = 0; j < 3; ++j) {
			int v = g.indices[mat.firstIndex + i + j];
			check(v < g.h->numVerts);
			f.id[j] = v;
			if (uv) {
				f.u = j ? std::min(f.u, coord(v, 0)) : coord(v, 0);
				f.v = j ? std::min(f.v, coord(v, 1)) : coord(v, 1);
			}
		}
		f.u &= -16 * w;
		f.v &= -16 * h;
		faces.push_back(f);
	}
	info.triangles += faces.size();
	bool triangles = false;
	for (size_t i = 0; i < faces.size(); ++i) {
		const Face &f = faces[i];
		auto next = [&](int a, int b) {
			if (i + 1 >= faces.size()) return -1;
			const auto &t = faces[i + 1];
			if (t.u != f.u || t.v != f.v || a == b) return -1;
			int v = t.third(a, b);
			return v == a || v == b ? -1 : v;
		};
		int rotation = -1, d = -1;
		for (int j = 0; j < 3; ++j) {
			int a = f.id[j], b = f.id[(j + 1) % 3], c = f.id[(j + 2) % 3];
			d = next(c, b);
			if (d >= 0 && d != a && a != b && a != c) {
				rotation = j;
				break;
			}
		}
		if (rotation < 0) {
			if (!triangles) cmd(0x40, 0);
			triangles = true;
			for (int v : f.id)
				emit(f, v);
			continue;
		}
		triangles = false;
		cmd(0x40, 2);
		for (int j = 0; j < 3; ++j)
			emit(f, f.id[(rotation + j) % 3]);
		emit(f, d);
		++i;
		int a = f.id[(rotation + 2) % 3], b = d;
		for (int j = 0;; ++j) {
			int v = next(a, b);
			if (v < 0) break;
			emit(f, v);
			(j & 1 ? b : a) = v;
			++i;
		}
	}
}

template <typename T> static void append(Bytes &bytes, const T *data, size_t n) {
	if (!n) return;
	const auto p = reinterpret_cast<const uint8_t *>(data);
	bytes.insert(bytes.end(), p, p + sizeof(T) * n);
}
static Bytes bake(const World &world, const WorldModel &wm, Data data) {
	auto h = data.get<ModelHeader>(0);
	if (h->magic != DS_FOURCC('D', 'M', 'D', 'L') || h->version != 2 || h->flags & MDL_SKINNED) return {};
	size_t off = sizeof(*h);
	auto frames = data.get<ModelFrame>(off, h->numFrames);
	off += sizeof(ModelFrame) * h->numFrames;
	auto atoms = data.get<ModelAtomic>(off, h->numAtomics);
	off += sizeof(ModelAtomic) * h->numAtomics;
	auto offsets = data.get<uint32_t>(off, h->numGeometries);
	List list;
	for (int i = 0; i < h->numGeometries; ++i) {
		Mesh g(data, offsets[i]);
		for (int j = 0; j < g.h->numMaterials; ++j) {
			auto key = name(g.materials[j].texture);
			if (key.empty() || list.texture(key) >= 0) continue;
			if (list.textures.size() >= 12) return {};
			auto t = world.texture(wm.txd, key);
			if (!t.width || !t.height) return {};
			list.textures.push_back(t);
		}
	}
	Vec lo{INT32_MAX, INT32_MAX, INT32_MAX}, hi{INT32_MIN, INT32_MIN, INT32_MIN};
	std::vector<Mesh> meshes;
	for (int a = 0; a < h->numAtomics; ++a) {
		if (atoms[a].geometry >= h->numGeometries) continue;
		meshes.emplace_back(data, offsets[atoms[a].geometry]);
		meshes.back().transform(matrix(frames, h->numFrames, atoms[a].frame), lo, hi);
	}
	if (meshes.empty()) return {};
	auto &info = list.info;
	int64_t d2 = 0;
	for (int k = 0; k < 3; ++k) {
		int half = (hi[k] - lo[k] + 511) >> 9;
		d2 += int64_t(half) * half;
		info.center[k] = lo[k] + (hi[k] - lo[k]) / 2;
		while ((std::max(std::abs(lo[k]), std::abs(hi[k])) >> info.scale) > 32767)
			++info.scale;
	}
	if (d2 > INT32_MAX) return {};
	info.radius = int(std::sqrt(double(d2))) + 32;
	info.hinge =
		hi[0] - lo[0] > 2048 && hi[1] - lo[1] < 2048 && (std::abs(lo[0]) < 1024 || std::abs(hi[0]) < 1024);
	list.cmd(0x31, 0);
	for (const auto &g : meshes)
		for (int j = 0; j < g.h->numMaterials; ++j) {
			list.material(g, g.materials[j]);
			if (list.words.size() * 4 > GX_MAX_BYTES) return {};
		}
	if (!info.triangles) return {};
	info.textures = list.textures.size();
	info.patches = list.patches.size();
	list.words[0] = list.words.size() - 1;
	// Dictionary order follows first occurrence. Four byte indices or
	// three 10-bit indices cover most models, with two halfwords for large lists.
	std::unordered_map<uint32_t, unsigned> index;
	std::vector<uint32_t> dictionary;
	for (auto word : list.words)
		if (index.emplace(word, dictionary.size()).second) dictionary.push_back(word);
	info.words = list.words.size();
	info.unique = dictionary.size();
	const unsigned group = gxGroup(info.unique);
	std::vector<uint32_t> codes((info.words + group - 1) / group);
	for (unsigned i = 0; i < info.words; ++i)
		codes[i / group] |= index.at(list.words[i]) << ((i % group) * (32 / group));
	Bytes bytes;
	append(bytes, &info, 1);
	append(bytes, list.textures.data(), info.textures);
	append(bytes, list.patches.data(), info.patches);
	append(bytes, dictionary.data(), dictionary.size());
	append(bytes, codes.data(), codes.size());
	return bytes;
}

// Preserve positive IDE numbers without expanding the resident DWLD tables.
// IDs index a flat file so a cache miss needs only one four-byte entry.
static void writeModelIds(const fs::path& root, Data data) {
	const auto& h = *data.get<WorldHeader>(0);
	check(h.magic == DS_FOURCC('D','W','L','D') && (h.version == 6 || h.version == 7));
	auto models = data.get<WorldModel>(h.modelsOffset,h.numModels);
	std::unordered_map<std::string,uint16_t> names;
	for (unsigned i=0; i<h.numModels; ++i) names.emplace(name(models[i].name),i);
	std::vector<WorldId> ids;
	std::vector<std::array<char,24>> loose;
	auto readIde = [&](const fs::path& file) {
		std::ifstream src(file);
		std::string line;
		bool objects = false;
		while (std::getline(src,line)) {
			std::replace(line.begin(),line.end(),',',' ');
			char key[25]{};
			if (std::sscanf(line.c_str(),"%24s",key)!=1 || key[0]=='#') continue;
			const auto section = name(key);
			if (section=="end") { objects=false; continue; }
			if (section=="objs" || section=="tobj" || section=="anim" || section=="weap" || section=="hier") { objects=true; continue; }
			int id;
			if (!objects || std::sscanf(line.c_str(),"%d %24s",&id,key)!=2 || id<=0 || id>65535) continue;
			auto it = names.find(name(key));
			if (ids.size()<=unsigned(id)) ids.resize(id+1);
			if (it==names.end()) {
				if (ids[id].modelPlusOne) continue;
				check(loose.size()<UINT16_MAX);
				loose.emplace_back();
				const auto model = name(key);
				std::copy(model.begin(),model.end(),loose.back().begin());
				ids[id] = {0,uint16_t(loose.size())};
				continue;
			}
			ids[id] = {uint16_t(it->second+1),uint16_t(fnv1a(it->first.c_str()))};
		}
	};
	readIde(root/"data/default.ide");
	std::ifstream gta(root/"data/gta.dat");
	std::string line;
	while (std::getline(gta,line)) {
		char path[256]{};
		if (std::sscanf(line.c_str()," IDE %255s",path)!=1) continue;
		std::replace(path,path+std::strlen(path),'\\','/');
		const auto file = name(path);
		if (file.rfind("data/maps/",0)==0 && file.find("..")==std::string::npos) readIde(root/file);
	}
	const WorldIdHeader header{WORLD_ID_MAGIC, WORLD_ID_VERSION, h.numModels, uint32_t(ids.size())};
	const auto file = root/"data/world.dids";
	const auto tmp = file.string()+".tmp";
	std::ofstream dst(tmp,std::ios::binary);
	dst.write(reinterpret_cast<const char*>(&header),sizeof header);
	dst.write(reinterpret_cast<const char*>(ids.data()),ids.size()*sizeof(WorldId));
	dst.write(reinterpret_cast<const char*>(loose.data()),loose.size()*24);
	dst.close();
	if (!dst) throw std::runtime_error("cannot write " + tmp);
	fs::rename(tmp,file);
	std::cout << std::count_if(ids.begin(),ids.end(),[](WorldId id){return id.modelPlusOne!=0;})
	          << " IDE model IDs, " << loose.size() << " loose names\n";
}

int main(int argc, char **argv) try {
	if (argc != 3) throw std::runtime_error("usage: world_gx ASSET_ROOT BUDGET_MIB|--ids-only");
	const fs::path root = argv[1], file = root / "data/world.dgx";
	const auto bytes = readFile(root / "data/world.dwld");
	writeModelIds(root,{bytes.data(),bytes.size()});
	if (!std::strcmp(argv[2],"--ids-only")) return 0;
	auto tmp = file;
	tmp += ".tmp";
	fs::remove(tmp);
	int64_t left = (std::stoll(argv[2]) - 2) * 1024 * 1024;
	for (const auto &e : fs::recursive_directory_iterator(root))
		if (e.is_regular_file() && e.path() != file) left -= e.file_size();
	World world({bytes.data(), bytes.size()}, root);
	const auto &h = world.h;
	auto inst = world.data.get<WorldInstance>(h.instancesOffset, h.numInstances);
	std::vector<unsigned> uses(h.numModels), order;
	for (unsigned i = 0; i < h.numInstances; ++i)
		if (inst[i].model < h.numModels && !inst[i].area) ++uses[inst[i].model];
	for (unsigned i = 0; i < h.numModels; ++i)
		if (uses[i] && !(world.models[i].flags >> 31)) order.push_back(i);
	std::stable_sort(order.begin(), order.end(), [&](unsigned a, unsigned b) {
		return uses[a] > uses[b] || (uses[a] == uses[b] && a * 2654435761u < b * 2654435761u);
	});
	std::vector<GxEntry> entries(h.numModels);
	Bytes out(sizeof(GxHeader) + entries.size() * sizeof(GxEntry));
	unsigned count = 0, covered = 0;
	for (auto i : order) {
		const auto &wm = world.models[i];
		auto d = world.exterior.find(name(wm.name) + ".dff");
		if (!d.n || d.n > 65536) continue;
		auto record = bake(world, wm, d);
		if (record.empty()) continue;
		auto checksum = gxChecksum(reinterpret_cast<const uint32_t *>(record.data()), record.size() / 4, i);
		append(record, &checksum, 1);
		if (record.size() > GX_MAX_BYTES || int64_t(out.size() + record.size()) > left) continue;
		entries[i] = {uint32_t(out.size()), fnv1a(name(wm.name).c_str()), uint16_t(record.size()), wm.txd};
		append(out, record.data(), record.size());
		++count;
		covered += uses[i];
	}
	if (!count) {
		fs::remove(file);
		std::cout << "No eligible models or capacity for world.dgx\n";
		return 0;
	}
	const GxHeader header{GX_MAGIC, GX_VERSION, h.numModels, uint32_t(out.size())};
	std::memcpy(out.data(), &header, sizeof header);
	std::memcpy(out.data() + sizeof header, entries.data(), entries.size() * sizeof(GxEntry));
	std::ofstream dst(tmp, std::ios::binary);
	dst.write(reinterpret_cast<const char *>(out.data()), out.size());
	dst.close();
	if (!dst) throw std::runtime_error("cannot write " + tmp.string());
	fs::rename(tmp, file);
	std::cout << count << "/" << order.size() << " exterior models, " << covered << " placements, "
			  << out.size() << " bytes\n";
} catch (const std::exception &e) {
	std::cerr << "world_gx: " << e.what() << '\n';
	return 1;
}
