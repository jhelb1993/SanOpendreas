#include "render/renderer.h"

#include <nds.h>
#include <math.h>
#ifdef GTASADS_SCMCAMTEST
#include <stdio.h>
#include "mem/mem.h"
#endif

#include "game/cj.h"
#include "game/collision.h"
#include "game/cutscene.h"
#include "game/entryexits.h"
#include "game/debugopts.h"
#include "game/pedmodel.h"
#include "game/peds.h"
#include "game/player.h"
#include "game/scm_host.h"
#include "game/timecycle.h"
#include "game/trig.h"
#include "game/vehiclemodel.h"
#include "game/vehicle.h"
#include "game/weaponmodel.h"
#include "game/weather.h"
#include "game/world.h"
#include "platform/video.h"
#include "platform/timing.h"
#include "render/sky.h"

namespace renderer {

// timecycle::worldLight for the placeholder geometry (u8 multiplier per channel)
static u8 s_lr = 255, s_lg = 255, s_lb = 255;
static inline u16 lit(int r5, int g5, int b5) { return RGB15(r5 * s_lr >> 8, g5 * s_lg >> 8, b5 * s_lb >> 8); }

// --- world geometry ---------------------------------------------------------
// Everything is emitted in player-local space: DS matrix registers are s20.12
// (+-2048), so absolute SA coords (~2500) overflow and clip the whole frame.
// The view transform only sees deltas, which stay tiny.

// int_barberA12 leaves a recess for the four translucent barbersmir1
// panels. Back the glass with a shaded surface in place of a reflection pass.
// Centre the span for v16 and overlap the jambs to seal oblique views.
static void drawBarberMirror(float px, float py, float pz) {
	if (fabsf(px - 415.64f) > 12.f || fabsf(py + 18.44f) > 14.f || fabsf(pz - 1002.f) > 6.f) return;
	glPushMatrix();
	glTranslatef(415.65f - px, 1002.35f - pz, py + 18.44f);
	glBindTexture(0, 0);
	glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE);
	glBegin(GL_QUADS);
	static constexpr v16 edges[] = { floattov16(-4.85f), floattov16(-2.04f), 0,
	                                 floattov16(2.04f), floattov16(4.85f) };
	for (int i = 0; i < 4; ++i) {
		const v16 left = edges[i], right = edges[i + 1];
		glColor(lit(9, 10, 10));
		glVertex3v16(0, floattov16(-1.35f), left);
		glVertex3v16(0, floattov16(-1.35f), right);
		glColor(lit(17, 19, 19));
		glVertex3v16(0, floattov16(1.3f), right);
		glColor(lit(21, 23, 22));
		glVertex3v16(0, floattov16(1.3f), left);
	}
	glEnd();
	glPopMatrix(1);
}

static void cellQuad(int cx, int cz, u16 color) {
	// CCW when seen from +y (above) so backface culling keeps it
	glColor(color);
	glTexCoord2t16(0, 0);
	glVertex3v16(inttov16(cx), 0, inttov16(cz));
	glVertex3v16(inttov16(cx), 0, inttov16(cz + 1));
	glVertex3v16(inttov16(cx + 1), 0, inttov16(cz + 1));
	glVertex3v16(inttov16(cx + 1), 0, inttov16(cz));
}

// A placeholder landmark: world-anchored box so motion reads. cx/cy are
// player-local SA deltas, s = half size, hgt = height. Vertices are emitted
// relative to the current anchor (adx, adz) at 1/8 of the scale(8) matrix.
static void box(float cx, float cy, float s, float hgt, float adx, float adz) {
	const float x0 = (cx - s - adx) * 0.125f, x1 = (cx + s - adx) * 0.125f;
	const float z0 = (-cy - s - adz) * 0.125f, z1 = (-cy + s - adz) * 0.125f; // SA y -> GL -z
	const float t = hgt * 0.125f;
	if (x1 < -7.5f || x0 > 7.5f || z1 < -7.5f || z0 > 7.5f) return; // outside v16 range
	glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_FOG);
	glBegin(GL_QUADS);
	glColor(lit(18, 17, 15));
	glTexCoord2t16(0, 0);
	glVertex3v16(floattov16(x0), 0, floattov16(z1)); glVertex3v16(floattov16(x1), 0, floattov16(z1));
	glVertex3v16(floattov16(x1), floattov16(t), floattov16(z1)); glVertex3v16(floattov16(x0), floattov16(t), floattov16(z1));
	glVertex3v16(floattov16(x1), 0, floattov16(z0)); glVertex3v16(floattov16(x0), 0, floattov16(z0));
	glVertex3v16(floattov16(x0), floattov16(t), floattov16(z0)); glVertex3v16(floattov16(x1), floattov16(t), floattov16(z0));
	glColor(lit(13, 12, 11));
	glVertex3v16(floattov16(x1), 0, floattov16(z1)); glVertex3v16(floattov16(x1), 0, floattov16(z0));
	glVertex3v16(floattov16(x1), floattov16(t), floattov16(z0)); glVertex3v16(floattov16(x1), floattov16(t), floattov16(z1));
	glVertex3v16(floattov16(x0), 0, floattov16(z0)); glVertex3v16(floattov16(x0), 0, floattov16(z1));
	glVertex3v16(floattov16(x0), floattov16(t), floattov16(z1)); glVertex3v16(floattov16(x0), floattov16(t), floattov16(z0));
	glColor(lit(25, 23, 21));
	glVertex3v16(floattov16(x0), floattov16(t), floattov16(z0)); glVertex3v16(floattov16(x1), floattov16(t), floattov16(z0));
	glVertex3v16(floattov16(x1), floattov16(t), floattov16(z1)); glVertex3v16(floattov16(x0), floattov16(t), floattov16(z1));
	glEnd();
	glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FOG);
}

void init() {
	glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK);
}

#ifdef GTASADS_PREDICTTEST
u32 skyUs, playerUs, reserveUs;
#endif

void draw() {
	const float px = player::g.x, py = player::g.y;
	float yaw = player::camYaw();
	float pitch = player::camPitch();

	// Cam-on-a-string: the eye sits on a sphere around CJ's chest. yaw 0 looks
	// north, so the eye is south of him (behind a north-facing ped). pitch is
	// radians above the horizon, positive looking down. Player-local space
	// keeps the view matrix inside the s20.12 range.
	const float dist = player::camDist(), lookH = player::camLookH();
	const float vz = player::viewZ();
	CameraAngles angles;
	CameraTrig trigValues;
	auto updateAngles = [&]() {
		const int y = int(yaw * 5215.19f) & 0x7fff;
		const int p = int(pitch * 5215.19f) & 0x7fff;
		angles = {sinLerp(y), cosLerp(y), sinLerp(p), cosLerp(p)};
		cameraTrig(&angles, &trigValues);
	};
	updateAngles();
	const auto& [sy, cy, sp, cp] = trigValues;
	const float horiz = cp * dist;
	float elx = sy * horiz;
	float ely = -cy * horiz;
	float eyeH = lookH + sp * dist;
	float eye[3], target[3], fovY = video::FOV_Y, rollDeg = 0.0f;
	const bool inCutscene = cutscene::view(eye, target, &fovY, &rollDeg);
	// Actors move after the VM tick. Sample the camera from their final pose.
	if (!inCutscene) scm_host::vm().refreshCamera();
	const auto& camera = scm_host::vm().camera();
	const auto& host = scm_host::host();
	const bool crane = host.inCrane() && !camera.active();
	const bool carView = !inCutscene && !crane && !camera.active() && player::g.inVehicle;
	const auto* bumper = carView && camera.bumper ? veh::get(player::vehicleId()) : nullptr;
	const bool cinema = carView && !bumper && camera.cinema;
	const auto& shop = scm_host::vm().ammu();
	const bool counter = shop.panel && !camera.active() && !crane && !carView;
	const bool scripted = !inCutscene && (camera.active() || crane || cinema || bumper || counter);
	float tanHalfX = video::TAN_HALF_FOV_X;
	if (scripted) {
		scm::CameraView view{{px + elx, py + ely, vz + eyeH}, {px, py, vz + lookH}};
		camera.apply(view);
		if (counter) {
			// Frame both sides of the counter without changing the chase camera.
			view.eye[0] = shop.clerk[0] - 3.1f;
			view.eye[1] = shop.counter[1] + 1.1f;
			view.eye[2] = shop.counter[2] + 1.75f;
			view.target[0] = (shop.clerk[0] + px) * .5f;
			view.target[1] = (shop.clerk[1] + py) * .5f;
			view.target[2] = shop.clerk[2] + 1.f;
		}
		if (bumper) {
			const auto* model = vehmdl::get(bumper->model);
			const float front = model ? model->bmax[1] + .15f : 2.f;
			for (int i = 0; i < 3; ++i) {
				view.eye[i] = bumper->pos[i] + front * bumper->fwd[i] + .3f * bumper->up[i];
				view.target[i] = view.eye[i] + 10.f * bumper->fwd[i];
			}
		}
		if (cinema) {
			// CCamera vehicle cinema mode, alternate low tracking angles.
			float s, c;
			trig::sincos(player::g.heading, s, c);
			const float side = (timing::vblanks() / 300) & 1 ? 5.f : -5.f;
			view.eye[0] = px + c*side + s*7.f;
			view.eye[1] = py + s*side - c*7.f;
			view.eye[2] = vz + 1.8f;
			view.target[2] = vz + .6f;
			view.fov = 58.f;
		}
		if (crane) {
			const auto& r = host.hoists[0];
			view.target[0] = r.x;
			view.target[1] = r.y;
			view.target[2] = r.z-r.length;
			view.eye[0] = r.x;
			view.eye[1] = r.y-10;
			view.eye[2] = view.target[2]+7;
		}
		if ((cinema || (!bumper && !crane && scm_host::rules().presentation.fixedCollision &&
		    camera.positioned && !camera.rig.active())) && col::available()) {
			col::Hit hit;
			if (col::castSegment(view.target,view.eye,hit)) {
				const float fraction=fmaxf(.01f,hit.t-.025f);
				for (int i=0; i<3; ++i)
					view.eye[i]=view.target[i]+fraction*(view.eye[i]-view.target[i]);
			}
		}
		rollDeg = view.roll;
		for (int i = 0; i < 3; ++i) {
			eye[i] = view.eye[i];
			target[i] = view.target[i];
		}
		if (view.fov != scm::CameraView::DefaultFov) {
			tanHalfX = tanf(view.fov * (3.14159265f / 360.f));
			fovY = atanf(tanHalfX * 0.75f) * (360.f / 3.14159265f);
		}
	}
	if (inCutscene || scripted) {
		elx = eye[0] - px;
		ely = eye[1] - py;
		eyeH = eye[2] - vz;
		const float dx = target[0] - eye[0], dy = target[1] - eye[1];
		if (dx || dy) yaw = atan2f(-dx, dy);
		if (dx || dy || eye[2] != target[2])
			pitch = atan2f(eye[2] - target[2], sqrtf(dx * dx + dy * dy));
	}

	const auto& rules = scm_host::rules();
	const bool photo = rules.photoView && !inCutscene && !scripted && !player::g.inVehicle &&
	                   (player::g.weaponType == player::WEAPON_CAMERA || player::g.weaponType == player::WEAPON_SNIPERRIFLE);
	if (photo) { elx = ely = 0; eyeH = 1.55f; }
	const bool sniperZoom = !inCutscene && !scripted && player::isSniperZoom();
	if (sniperZoom) {
		fovY = 22.0f;
		elx = 0.0f; ely = 0.0f; eyeH = 1.55f;
	}
	// Offset only the rendered view. Culling and the sky use the same angles.
	const auto& fx=rules.presentation;
	if (!inCutscene) {
		if (fx.drunk) {
			float s,c;
			trig::sincos(fx.phase*.003141593f,s,c);
			const float strength=fx.drunk/255.f;
			yaw+=s*strength*.12f;
			pitch+=c*strength*.08f;
			rollDeg+=s*strength*7;
		}
		if (fx.bumpMs) {
			const float weight=fx.bumpMs/280.f;
			yaw+=weight*fx.bumpX;
			pitch+=weight*fx.bumpY;
		}
		if (fx.shakeMs) {
			float s,c;
			trig::sincos((fx.duration-fx.shakeMs)*(.023f+fx.pattern*.009f),s,c);
			const float strength=fx.amplitude*.018f*fx.shakeMs/fx.duration;
			yaw+=s*strength;
			pitch+=c*strength;
		}
		if (fx.haze && weather::g.heatHaze>0 && !world::area()) {
			float s,c;
			trig::sincos(fx.phase*.01f,s,c);
			pitch+=s*.003f*weather::g.heatHaze;
		}
	}
	// sky first (constant far depth), it also latches the frame's fog/clear
	if (inCutscene || scripted || fx.drunk || fx.bumpMs || fx.shakeMs || fx.haze) {
		updateAngles();
	}
	auto& sight=scm_host::host().sight;
	sight={{px+elx,py+ely,vz+eyeH},sy,cy,sp,cp,tanHalfX,rules.nearClip,video::FAR_PLANE};
	if (inCutscene || sniperZoom) sight.tanX=tanf(fovY*(3.14159265f/360.f))*(4.f/3.f);
	if (rollDeg) trig::sincos(rollDeg*(3.14159265f/180.f),sight.sr,sight.cr);
	const sky::View view{ angles, sight.eye[0], sight.eye[1], sight.eye[2], yaw, pitch };
#ifdef GTASADS_PREDICTTEST
	const u32 skyStart = timing::ticks();
#endif
#if defined(GTASADS_DEBUG) && defined(GTASADS_SCMCAMTEST)
	static int previous = 0;
	const int phase = !scripted ? 0 : camera.remaining ? 4 : !camera.move.running() ? 3 :
	                  camera.move.elapsed >= 600 ? 2 : 1;
	if (phase != previous) {
		if (FILE* f = fopen("fat:/scmcam.txt", phase == 1 ? "w" : "a")) {
			fprintf(f, "phase=%d dxCm=%d fovY=%d heap=%d\n", phase, (int)(elx*100), (int)fovY, mem::check());
			fclose(f);
		}
		previous = phase;
	}
#endif
	sky::draw(view, inCutscene || scripted, rules.nearClip);
#ifdef GTASADS_PREDICTTEST
	skyUs = timing::usSince(skyStart);
#endif
	const bool customProj = rules.nearClip != video::NEAR_PLANE || fabsf(fovY - video::FOV_Y) > 0.25f;
	if (customProj) {
		glMatrixMode(GL_PROJECTION);
		glLoadIdentity();
		gluPerspective(fovY, 256.0f / 192.0f, rules.nearClip, video::FAR_PLANE);
		glMatrixMode(GL_MODELVIEW);
	}
	timecycle::worldLight(s_lr, s_lg, s_lb);
	// wet ground reads darker (CWeather::WetRoads; road reflections not ported)
	const int wet = 256 - (int)(weather::g.wetRoads * 64.0f);
	s_lr = (u8)(s_lr * wet >> 8); s_lg = (u8)(s_lg * wet >> 8); s_lb = (u8)(s_lb * wet >> 8);
	u8 lr = 255, lg = 255, lb = 255;
	if (dbg::opts.pedLight) timecycle::pedLight(lr, lg, lb);
	if (!inCutscene && fx.vision==scm::Presentation::Night) {
		s_lr=lr=95; s_lg=lg=255; s_lb=lb=105;
	} else if (!inCutscene && fx.vision==scm::Presentation::Infrared) {
		s_lr=65; s_lg=75; s_lb=215;
		lr=255; lg=125; lb=45;
	}
	// Interior fill affects the player only. Preserve deliberate vision tints.
	if (!inCutscene && fx.interiorLight && fx.vision==scm::Presentation::Normal && dbg::opts.pedLight) {
		const auto& c=timecycle::current();
		auto fill=[](u8 ambient) { return u8(128+(ambient>>1)); };
		cj::setLight(fill(c.ambObjR),fill(c.ambObjG),fill(c.ambObjB));
	} else cj::setLight(lr, lg, lb);
	pedmodel::setLight(lr, lg, lb);

	glLoadIdentity();
	if (rollDeg != 0.0f) glRotatef(rollDeg, 0.0f, 0.0f, 1.0f);
	glRotatef(pitch * 57.2958f, 1.0f, 0.0f, 0.0f);
	glRotatef(-yaw * 57.2958f, 0.0f, 1.0f, 0.0f);
	int translation[3];
	cameraTranslation(translation, -elx, -eyeH, ely);
	glTranslatef32(translation[0], translation[1], translation[2]);

#ifdef GTASADS_PREDICTTEST
	const u32 playerStart = timing::ticks();
#endif
	s32 attached[12];
	if (cutscene::isOriginal()) cutscene::drawPlayer(px, py, vz);
	else if (!rules.processWorld || rules.playerRemoved || rules.hidePlayer || photo || sniperZoom || player::hiddenInVehicle() || (!scripted && player::vehicleId() < 0 && dist < (world::area() ? 1.35f : 0.45f))) {}
	else if (player::attachedMatrix(px, py, vz, attached)) cj::drawBasis(attached);
	else cj::draw(0.0f, 0.0f, player::g.z - vz, player::g.heading);
#ifdef GTASADS_PREDICTTEST
	playerUs = timing::usSince(playerStart);
#endif
	// vehicles right after CJ (their own light0: the sun), then the map's budget
	if (rules.processWorld) veh::draw({ px, py, vz, px + elx, py + ely, vz + eyeH, yaw, pitch });
	cutscene::drawActors(px, py, vz);
	if (rules.processWorld) {
		// debug collision overlay before the map: the map's polygon budget yields to it
		col::drawDebug(px, py, vz, px, py, player::g.z);

		// map after CJ: the polygon budget drops far map objects, never CJ.
		// light0 = world light (see world.cpp compile(): ambient * light colour)
		const u16 worldLight=RGB15(s_lr >> 3, s_lg >> 3, s_lb >> 3);
		glLight(0, worldLight, 0, floattov10(-0.99f), 0);
		const peds::View pedView = { px, py, vz, px + elx, py + ely, vz + eyeH, yaw, pitch };
#ifdef GTASADS_PREDICTTEST
		const u32 reserveStart = timing::ticks();
#endif
		peds::Visible visible;
		const int pedReserve = peds::reservePolys(pedView, visible);
#ifdef GTASADS_PREDICTTEST
		reserveUs = timing::usSince(reserveStart);
#endif
		if (world::area() == 2 && dbg::opts.world) drawBarberMirror(px, py, vz);
		world::draw({ px + elx, py + ely, vz + eyeH, yaw, pitch, px, py, vz, pedReserve, tanHalfX, worldLight });
		// peds after the vehicles (their own polygon budget, nearest first)
		if (visible.count || visible.driverCount) peds::draw(pedView, visible);
		weaponmodel::drawEffects(px, py, vz, yaw, pitch);
		scm_host::drawWorldEffects(px, py, vz, yaw);
		entryexits::drawMarker(px, py, vz);

		if (dbg::opts.ground || !world::ready()) {
			// world patch: anchor on the cell grid nearest the player, scale 8 -> one
			// emitted unit is one ground cell (8 SA units). Anchor delta stays small.
			const int ax = (int)floorf(px * 0.125f), ay = (int)floorf(py * 0.125f);
			const float adx = ax * 8.0f - px, adz = -(ay * 8.0f - py);
			glPushMatrix();
			glTranslatef(adx, 0.0f, adz);
			glScalef(8.0f, 8.0f, 8.0f);
			glDisable(GL_TEXTURE_2D);
			glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FOG);
			glBegin(GL_QUADS);
			for (int i = -6; i < 6; i++)
				for (int j = -6; j < 6; j++) {
					const int cx = ax + i, cyi = ay + j;    // absolute cell coords (colour only)
					cellQuad(i, -j - 1, (cx + cyi) & 1 ? lit(9, 15, 7) : lit(10, 10, 11));
				}
			glEnd();
			box(2488.0f - px, -1674.0f - py, 1.5f, 6.0f, adx, adz);
			box(2502.0f - px, -1652.0f - py, 2.0f, 9.0f, adx, adz);
			box(2495.0f - px, -1640.0f - py, 1.0f, 3.0f, adx, adz);
			glEnable(GL_TEXTURE_2D);
			glPopMatrix(1);
		}

		if (!sniperZoom && !rules.playerRemoved) {
			if (!inCutscene && !player::g.inVehicle && !player::isParachuting() && !player::isSwimming())
				weaponmodel::drawShadow(0.0f, player::g.z - vz, 0.0f, 0.48f, 0.48f, player::g.heading);
			if (player::isParachuting()) weaponmodel::drawParachute(0.0f, 0.0f, 0.0f, player::g.heading);
		}
		if (world::area() == 0) sky::drawWeatherFx(view);
	}
	if (sniperZoom && !video::photoPending()) {
		// Sniper scope crosshair + vignette overlay (v16 coords 0..256 x 0..192)
		glMatrixMode(GL_PROJECTION);
		glLoadIdentity();
		glOrthof32(0, 256, 192, 0, -4096, 4096);
		glMatrixMode(GL_MODELVIEW);
		glLoadIdentity();
		glDisable(GL_TEXTURE_2D);
		glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(63));
		glColor(RGB15(0, 0, 0));
		glBegin(GL_QUADS);
		// Outer scope bars (top, bottom, left, right)
		glVertex3v16(0, 0, 0); glVertex3v16(256, 0, 0); glVertex3v16(256, 18, 0); glVertex3v16(0, 18, 0);
		glVertex3v16(0, 174, 0); glVertex3v16(256, 174, 0); glVertex3v16(256, 192, 0); glVertex3v16(0, 192, 0);
		glVertex3v16(0, 18, 0); glVertex3v16(28, 18, 0); glVertex3v16(28, 174, 0); glVertex3v16(0, 174, 0);
		glVertex3v16(228, 18, 0); glVertex3v16(256, 18, 0); glVertex3v16(256, 174, 0); glVertex3v16(228, 174, 0);
		// Crisp green crosshair hairlines + center tick
		glColor(RGB15(4, 31, 4));
		glVertex3v16(28, 95, 0); glVertex3v16(228, 95, 0); glVertex3v16(228, 97, 0); glVertex3v16(28, 97, 0);
		glVertex3v16(127, 18, 0); glVertex3v16(129, 18, 0); glVertex3v16(129, 174, 0); glVertex3v16(127, 174, 0);
		glEnd();
		glEnable(GL_TEXTURE_2D);
	}
	if (customProj || sniperZoom) {
		glMatrixMode(GL_PROJECTION);
		glLoadIdentity();
		gluPerspective(video::FOV_Y, 256.0f / 192.0f, video::NEAR_PLANE, video::FAR_PLANE);
		glMatrixMode(GL_MODELVIEW);
	}
}

int polyCount() { int n = 0; glGetInt(GL_GET_POLYGON_RAM_COUNT, &n); return n; }
int vertCount() { int n = 0; glGetInt(GL_GET_VERTEX_RAM_COUNT, &n); return n; }

}
