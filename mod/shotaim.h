#pragma once
// Our own rounds aimed at the bodies we draw for other players (docs/reference/features/shot-sync.md, "Shots miss other players").
// The game aims a round at the place its camera ray (the reticle) first hits and fires it from the muzzle toward there. The bodies
// drawn for other players are clones of a Sam body without a physics shape the ray can meet (the capsule collide.h adds does not meet
// bullets), so the ray passes through the body and the round goes toward whatever lies behind: from the muzzle, below and left of the
// camera, that line passes the chest 0.6 to 0.8 m off. shotaim::aim re-aims one of our records when the camera ray passes within
// RadiusM of a drawn body's axis and the game's own round met the camera ray beyond that body (it aimed past it): the round then goes
// from the muzzle to the camera ray's place nearest the body's axis, as it would at a body the ray can hit.
// From Stranded Together's PartnerAimRule (native/mod/shot_wire.hpp, shot_sync.cpp), for any number of bodies: the nearest body along
// the camera ray that it passes wins; whatever the game's round hit in front (a rock, an enemy, a vehicle) still wins.
// A round that needs no turn, because the game's own already runs into him, counts for him as well (live 2026-12-25: a rifle ten metres off, the
// reticle at his feet: thirteen rounds through him and not one said so).
//
// Off unless this player is in an active hostile run with full damage, and only at bodies of runners who can be hurt by him: ordinary
// play and co-op gunfire at enemies near a friend are never bent (active()). Pure: no game, no sockets.
#include "hostiledmg.h"
#include <array>
#include <cstdint>
#include <vector>
namespace mod::shotaim {
constexpr double RadiusM=0.3;       // how far off a body's axis the camera ray may pass and still be on it
constexpr double MaxM=120.0;        // the camera ray's distance to the body at which it stops counting
constexpr double MinM=1.0;          // nearer than this along the ray is the camera's own surroundings (and a body behind the camera)
constexpr double BeyondM=0.75;      // the game's round meets the camera ray this far beyond the body: it aimed past it
constexpr double GapM=0.5;          // the game's round must pass this close to the camera ray, else it does not follow it: left alone
constexpr double MaxDegrees=45.0;   // the most a round is turned (the setting hostile_aim_degrees; Stranded Together's 20 refuses a body 2 m from the muzzle: the camera sits ~2 m behind the muzzle and ~0.9 m beside it, so the turn is ~atan(0.9 / 2) = 24 degrees there)
constexpr double MaxDegreesLimit=90.0;   // what the setting may be
constexpr double FreshMs=150.0;     // a published camera and bodies older than this are not used
constexpr double BaseUpM=0.1,TopUpM=1.75;   // a drawn body's axis: from its root up to its head (a standing Sam)
constexpr size_t MaxBodies=32;      // the most bodies a view holds (the nearest to the camera)
struct Body {uint64_t id=0;double base[3]={},top[3]={};};   // a drawn body's axis: root (a little up) to head; the game's axes (z up)
struct Round {double o[3]={};float d[3]={};};                // the round's start (the muzzle) and its direction (unit)
struct Camera {double at[3]={},fwd[3]={};};                  // the camera's place and forward (unit)
enum class Verdict : uint8_t {
    fixed,     // re-aimed: Out::dir set
    none,      // no body is on the camera ray (or it is behind the camera or too far)
    nearer,    // the game's round meets the camera ray at or before the body: it hit something there
    notRay,    // the game's round does not follow the camera ray: left alone
    tooBig,    // the change would be over MaxDegrees, or the muzzle is at the body: left alone
};
const char* name(Verdict);
struct Out {Verdict verdict=Verdict::none;float dir[3]={};double along=-1,meet=-1,gap=-1;uint64_t target=0;double degrees=-1,limit=0;double miss=-1,missAlong=-1;uint64_t missId=0;uint64_t hits=0;};   // hits: whose body stands on the round's way, turned or as the game aimed it (0: nobody's), whatever else may be in between.   // miss: the nearest any body's axis comes to the camera ray (along it at missAlong, body missId), for the log when none is on it   // along: the camera ray's distance to the body it passes; meet: where the game's round meets the ray (1e9: parallel); gap: how far apart there
Out aim(const Round&,const Camera&,const std::vector<Body>&,double radius=RadiusM,double maxDegrees=MaxDegrees);   // Out::degrees: the turn it would make (-1: not measured), limit: maxDegrees
// May our own rounds be bent at all: this player's hostile run is under way, he opted in, hostile damage is full here, he is in the world,
// up and out of the start and finish zones.
struct Gate {bool optedIn=false,hostileRun=false,running=false,inWorld=false,down=false,safeZone=false;hostiledmg::Level level=hostiledmg::Level::Stamina;};
bool active(const Gate&);
// The first reason the aim is off ("" when it is on), in the order active() tests them: for the log.
const char* why(const Gate&);
// The camera's forward (row 1 of its rotation, the game's second row as for a body) as a unit vector; false when the rows are not a rotation.
bool forward(const std::array<float,9>& rows,double (&out)[3]);
}
