#pragma once
#include <stdint.h>
#ifdef __cplusplus
namespace pc_ped { struct State; }
namespace scm { struct ObjectPose; union Param; struct Animation; }
namespace anim { struct Skeleton; }
namespace mp { class Session; struct MapIcon; }
namespace mp_game {
const mp::Session& radarSession();
void standOnObject(unsigned slot,float x,float y,float z);
void followObject();
int surfObject();
void streamError();
unsigned hitReaction(const pc_ped::State* actor,float& weight);
void captureBones(const pc_ped::State* actor,const anim::Skeleton& rig,const int32_t* matrices,float lift);
int capacity();
bool scriptBone(int handle,int node,scm::ObjectPose& out);
void stepScripts(float dt);
void stopScriptPose(int handle,bool smooth=false);
bool drawScriptPose(int handle,const unsigned char* light);
float gravityScale();
bool ghostCars();
bool enforceBounds(float& x,float& y,float& z,float& vx,float& vy,float& vz);
void stuntStep();
bool checkpoint(bool race,float& x,float& y);
int occupant(int car,int seat);
int carOf(int actor);
const pc_ped::State* remote(int actor);
int model(int handle);
unsigned specialAction();
unsigned drunkLevel();
float steeringInput(float axis,bool blocked);
bool widescreen();
bool showClock();
bool showZones();
bool weaponsAllowed();
const char* serverInfo(bool name,int& port);
void clickTextDraw(unsigned id);
int networkUI(unsigned op,int arg);
void networkChat(const char* line);
void setNetworkAction(unsigned action);
int networkAction(unsigned id);
void networkTuning(const scm::Param* args);
void networkEdit(bool attached,const scm::Param* args);
int playerStat(unsigned id,bool ping);
bool handleProp(bool fire,bool drop);
bool drinking();
int localSkin();
unsigned gaitSkin();
void playAnimation(int actor,const scm::Animation& anim);
float animationCommand(int actor,int op,const char* name,float value);
bool controllable();
bool frozen();
void drown();
void fall(int points);
void windup(float heading,float pitch);
int knifeTarget(float heading);
bool knifeVictim();
void finishKnife(int target,float heading);
void strike(float heading,int weapon,float pitch);
int freeSeat(int slot,bool passenger);
bool startBoard(int slot,unsigned seat);
bool finishBoard();
void cancelBoard();
bool warpSeat(int slot,unsigned place);
unsigned seat();
void leaveCar();
bool passenger();
int passengerCount(int car);
bool switchSeat();
float towLength();
bool coupled(int first,int second);
bool driveTrain(int throttle,bool brake);
void drive(float vx,float vy,int steer,int keys);
void seats(int slot,const float* seat,const unsigned char* light);
const pc_ped::State* actor(int index);
bool traceBody(int index,const float* origin,const float* direction,float& range);
int actorHandle(int index);
void heavyImpact(int owner,int target,int weapon,int damage);
bool teammate(int index);
void heavyCar(int slot,int damage,int owner);
void fire(int index,int weapon,const float* origin,const float* hit,int car);
}
#endif
#ifdef __cplusplus
extern "C" {
#endif
#include "platform/pc/world_view.h"
enum mp_key { MP_UP, MP_DOWN, MP_LEFT, MP_RIGHT, MP_ACCEPT, MP_BACK, MP_DELETE };
void mp_boot_open(const char *settings);
int mp_boot_frame(uint32_t now);
void mp_open(const char *settings);
void mp_close(void);
int mp_visible(void);
int mp_connecting(void);
typedef struct { float x,y,z,yaw,pitch; } mp_camera;
int mp_fixed_view(pc_world_view *view,mp_camera *saved);
int mp_connect_view(pc_world_view *view,mp_camera *saved);
void mp_restore_view(pc_world_view *view,const mp_camera *saved);
int mp_modal(void);
int mp_server_menu(void);
int mp_object_editor(void);
int mp_pointer(float x,float y,float width,float height,int clicks);
int mp_selecting_labels(void);
int mp_dialog_input(void);
int mp_password(void);
unsigned mp_dialog_revision(void);
void mp_keypress(enum mp_key key, uint32_t now);
int mp_typing(void);
void mp_chat_open(void);
void mp_chat_cancel(void);
void mp_chat_send(void);
void mp_chat_delete(void);
void mp_chat_forward_delete(void);
void mp_chat_move(int delta);
unsigned mp_chat_cursor(void);
void mp_chat_recall(int direction);
void mp_chat_scroll(int direction);
void mp_chat_toggle(void);
void mp_request_capture(void);
void mp_capture_frame(int width,int height);
int mp_quit_requested(void);
unsigned mp_fps_limit(void);
void mp_chat_notice(const char* text);
const char* mp_draft(void);
void mp_text(const char *input);
void mp_text_codepoint(unsigned cp);
int mp_playing(void);
void mp_map_toggle(void);
int mp_map_open(void);
int mp_pending_ground(void);
void mp_scores(int open);
int mp_scores_open(void);
int mp_spectating(void);
int mp_dead(void);
void mp_choose_class(void);
void mp_camera_sway(float* yaw,float* pitch);
void mp_draw_class(const unsigned char* light);
int mp_draw_local(const unsigned char* light);
void mp_tick(uint32_t now, pc_world_view *view);
void mp_draw(float width, float height);
#ifdef __cplusplus
}
#endif
