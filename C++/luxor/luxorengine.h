#include <memory>
class LuxorEngine;
using LuxorEnginePtr = std::shared_ptr<LuxorEngine>;

#ifndef LUXOR_ENGINE_H
#define LUXOR_ENGINE_H

#include "engine.h"
#include "animation.h"
#include "transform.h"
#include <string>
#include <vector>

// The transforms of the lamp's subgraph that the engine drives (see
// luxor.cpp for how they nest). "all" carries the lamp over the floor
// (position and heading); "spin" and "flip" are used only in the air, by
// the pirouette and the somersault; "neck" is the head's yaw, kept apart
// from the head's pitch ("cupula") so the two never mix.
struct LuxorJoints {
  TransformPtr all, spin, flip, base, haste1, haste2, haste3, neck, cupula, lampada;
};

// The lamp's state machine: "up" or "down", at most one animation running.
// Movements apply differences, so each animation starts where the previous
// one left the joints. Animations are built when requested, since the new
// jumps depend on where the head is looking at that moment.
class LuxorEngine : public Engine {
  LuxorJoints m_j;
  bool m_reverse;
  std::string m_status;
  AnimationPtr m_curr_anim;
  float m_heading;      // body direction, degrees around y (0 = +z)
  float m_headAngle;    // head yaw relative to the body, degrees
  float m_x, m_z;       // where the lamp will be when the animation ends

protected:
  LuxorEngine (const LuxorJoints& joints);

public:
  static LuxorEnginePtr Make (const LuxorJoints& joints);
  virtual ~LuxorEngine ();

  // from the course's engine
  bool StandUp ();
  bool StandDown ();
  bool JumpForward ();
  bool JumpBackward ();
  bool TurnHead (float angle);

  // new movements
  bool JumpToGaze ();     // turn to where the head looks, jump there with a pirouette
  bool Somersault ();     // jump forward with a front flip

  void Reset ();          // back to the starting pose and place
  bool IsBusy () const;
  const std::string& GetStatus () const;

  virtual void Update (float dt);

private:
  bool FitsOnStage (float heading, float distance) const;
  void Start (const std::vector<MovementPtr>& moves, bool reverse);
};

#endif
