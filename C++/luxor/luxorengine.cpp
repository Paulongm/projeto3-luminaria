#include "luxorengine.h"
#include "linearinterpolator.h"
#include "cubicinterpolator.h"
#include <cmath>

static const float JUMP_DISTANCE = 90.0f;   // forward reach of every jump
static const float STAGE_RADIUS = 200.0f;   // the lamp does not leave this circle
static const float START_X = 0.0f, START_Z = -60.0f;
static const float MAX_HEAD_ANGLE = 150.0f;

static float Rad (float degrees) { return degrees * 3.14159265358979f / 180.0f; }

// one linear channel per joint, from angle a0 to a1 around x (the pose table)
static void RotateX (const MovementPtr& move, const TransformPtr& trf, float a0, float a1)
{
  move->AddRotation(trf, LinearInterpolator::Make(Vec3{a0, 0.0f, 0.0f}, Vec3{a1, 0.0f, 0.0f}));
}

static void RotateY (const MovementPtr& move, const TransformPtr& trf, float a0, float a1)
{
  move->AddRotation(trf, LinearInterpolator::Make(Vec3{0.0f, a0, 0.0f}, Vec3{0.0f, a1, 0.0f}));
}

static MovementPtr StandDownMove (const LuxorJoints& j)
{
  MovementPtr move = Movement::Make(0.5f);
  RotateX(move, j.haste1, 0.0f, -30.0f);
  RotateX(move, j.haste2, 0.0f, 120.0f);
  RotateX(move, j.haste3, 0.0f, -120.0f);
  RotateX(move, j.cupula, 0.0f, 30.0f);
  return move;
}

// The course's jump, from the crouched ("down") pose back to it, in four
// movements: crouch, rise, fall, settle. `apex` is the height reached; the
// root flies along two Hermite cubics joined smoothly at the top.
static std::vector<MovementPtr> JumpMoves (const LuxorJoints& j, float apex)
{
  MovementPtr crouch = Movement::Make(0.3f);
  RotateX(crouch, j.haste1, -30.0f, -40.0f);
  RotateX(crouch, j.haste2, 120.0f, 150.0f);
  RotateX(crouch, j.haste3, -120.0f, -145.0f);
  RotateX(crouch, j.cupula, 30.0f, 60.0f);

  MovementPtr rise = Movement::Make(0.5f);
  rise->AddTranslation(j.all, CubicInterpolator::Make(Vec3{0.0f, 0.0f, 0.0f}, Vec3{0.0f, 1.0f, 1.0f},
                                                      Vec3{0.0f, apex, 50.0f}, Vec3{0.0f, 0.0f, 100.0f}));
  RotateX(rise, j.base, 0.0f, -30.0f);
  RotateX(rise, j.haste1, -40.0f, 10.0f);
  RotateX(rise, j.haste2, 150.0f, 50.0f);
  RotateX(rise, j.haste3, -145.0f, -50.0f);
  RotateX(rise, j.cupula, 60.0f, 65.0f);

  MovementPtr fall = Movement::Make(0.5f);
  fall->AddTranslation(j.all, CubicInterpolator::Make(Vec3{0.0f, apex, 50.0f}, Vec3{0.0f, 0.0f, 100.0f},
                                                      Vec3{0.0f, 0.0f, JUMP_DISTANCE}, Vec3{0.0f, -1.0f, 1.0f}));
  RotateX(fall, j.base, -30.0f, 0.0f);
  RotateX(fall, j.haste1, 10.0f, -60.0f);
  RotateX(fall, j.haste2, 50.0f, 160.0f);
  RotateX(fall, j.haste3, -50.0f, -165.0f);
  RotateX(fall, j.cupula, 65.0f, 60.0f);

  MovementPtr settle = Movement::Make(0.3f);
  RotateX(settle, j.haste1, -60.0f, -30.0f);
  RotateX(settle, j.haste2, 160.0f, 120.0f);
  RotateX(settle, j.haste3, -165.0f, -120.0f);
  RotateX(settle, j.cupula, 60.0f, 30.0f);

  return {crouch, rise, fall, settle};
}

// A full turn split over the rise and the fall. Cubic channels with zero
// tangents at both ends and matching tangents at the top (270 per movement,
// both lasting the same) ease in and out with continuous angular speed.
static void FullTurn (const MovementPtr& rise, const MovementPtr& fall, const TransformPtr& trf, const Vec3& axis)
{
  rise->AddRotation(trf, CubicInterpolator::Make(Vec3{0.0f, 0.0f, 0.0f}, Vec3{0.0f, 0.0f, 0.0f},
                                                 axis * 180.0f, axis * 270.0f));
  fall->AddRotation(trf, CubicInterpolator::Make(axis * 180.0f, axis * 270.0f,
                                                 axis * 360.0f, Vec3{0.0f, 0.0f, 0.0f}));
}

LuxorEngine::LuxorEngine (const LuxorJoints& joints)
: m_j(joints),
  m_reverse(false),
  m_status("up"),
  m_curr_anim(),
  m_heading(0.0f),
  m_headAngle(0.0f),
  m_x(START_X),
  m_z(START_Z)
{
  Reset();
}

LuxorEnginePtr LuxorEngine::Make (const LuxorJoints& joints)
{
  return LuxorEnginePtr(new LuxorEngine(joints));
}

LuxorEngine::~LuxorEngine ()
{
}

// Puts every joint back in the assembled "up" pose: only the translations
// that mount each piece on the previous one, no rotation.
void LuxorEngine::Reset ()
{
  m_curr_anim = nullptr;
  m_reverse = false;
  m_status = "up";
  m_heading = 0.0f;
  m_headAngle = 0.0f;
  m_x = START_X;
  m_z = START_Z;
  for (const TransformPtr& t : {m_j.all, m_j.spin, m_j.flip, m_j.base, m_j.haste1, m_j.haste2,
                                m_j.haste3, m_j.neck, m_j.cupula, m_j.lampada})
    t->LoadIdentity();
  m_j.all->Translate(START_X, 0.0f, START_Z);
  m_j.haste1->Translate(0.0f, 4.0f, 0.0f);
  m_j.haste2->Translate(0.0f, 17.15f, 0.0f);
  m_j.haste3->Translate(0.0f, 16.78f, 0.0f);
  m_j.neck->Translate(0.0f, 18.12f, 0.0f);
  m_j.lampada->Translate(0.0f, 8.4f, 9.0f);
}

bool LuxorEngine::IsBusy () const { return m_curr_anim != nullptr; }

const std::string& LuxorEngine::GetStatus () const { return m_status; }

bool LuxorEngine::FitsOnStage (float heading, float distance) const
{
  float x = m_x + distance * std::sin(Rad(heading));
  float z = m_z + distance * std::cos(Rad(heading));
  return std::sqrt(x * x + z * z) <= STAGE_RADIUS;
}

void LuxorEngine::Start (const std::vector<MovementPtr>& moves, bool reverse)
{
  m_curr_anim = Animation::Make(moves);
  m_reverse = reverse;
}

bool LuxorEngine::StandDown ()
{
  if (IsBusy() || m_status != "up")
    return false;
  Start({StandDownMove(m_j)}, false);
  m_status = "down";     // next status
  return true;
}

bool LuxorEngine::StandUp ()
{
  if (IsBusy() || m_status != "down")
    return false;
  Start({StandDownMove(m_j)}, true);   // the same movement, backwards
  m_status = "up";
  return true;
}

bool LuxorEngine::JumpForward ()
{
  if (IsBusy() || m_status != "down" || !FitsOnStage(m_heading, JUMP_DISTANCE))
    return false;
  Start(JumpMoves(m_j, 30.0f), false);
  m_x += JUMP_DISTANCE * std::sin(Rad(m_heading));
  m_z += JUMP_DISTANCE * std::cos(Rad(m_heading));
  return true;
}

bool LuxorEngine::JumpBackward ()
{
  if (IsBusy() || m_status != "down" || !FitsOnStage(m_heading, -JUMP_DISTANCE))
    return false;
  Start(JumpMoves(m_j, 30.0f), true);
  m_x -= JUMP_DISTANCE * std::sin(Rad(m_heading));
  m_z -= JUMP_DISTANCE * std::cos(Rad(m_heading));
  return true;
}

bool LuxorEngine::TurnHead (float angle)
{
  if (IsBusy() || std::fabs(m_headAngle + angle) > MAX_HEAD_ANGLE)
    return false;
  MovementPtr move = Movement::Make(0.15f);
  RotateY(move, m_j.neck, 0.0f, angle);
  Start({move}, false);
  m_headAngle += angle;
  return true;
}

// New movement: the lamp looks somewhere, hops in place turning its body
// there (the neck turns back by the same amount, so the head keeps looking
// at the same spot), and jumps that way doing a full pirouette in the air.
bool LuxorEngine::JumpToGaze ()
{
  float target = m_heading + m_headAngle;
  if (IsBusy() || !FitsOnStage(target, JUMP_DISTANCE))
    return false;

  std::vector<MovementPtr> moves;
  if (m_status == "up")
    moves.push_back(StandDownMove(m_j));

  if (std::fabs(m_headAngle) > 0.5f) {
    float half = m_headAngle / 2.0f;
    MovementPtr hopUp = Movement::Make(0.22f);
    hopUp->AddTranslation(m_j.all, LinearInterpolator::Make(Vec3{0.0f, 0.0f, 0.0f}, Vec3{0.0f, 7.0f, 0.0f}));
    RotateY(hopUp, m_j.all, 0.0f, half);
    RotateY(hopUp, m_j.neck, 0.0f, -half);
    MovementPtr hopDown = Movement::Make(0.22f);
    hopDown->AddTranslation(m_j.all, LinearInterpolator::Make(Vec3{0.0f, 7.0f, 0.0f}, Vec3{0.0f, 0.0f, 0.0f}));
    RotateY(hopDown, m_j.all, 0.0f, half);
    RotateY(hopDown, m_j.neck, 0.0f, -half);
    moves.push_back(hopUp);
    moves.push_back(hopDown);
  }

  std::vector<MovementPtr> jump = JumpMoves(m_j, 34.0f);
  FullTurn(jump[1], jump[2], m_j.spin, Vec3{0.0f, 1.0f, 0.0f});
  moves.insert(moves.end(), jump.begin(), jump.end());
  Start(moves, false);

  m_heading = target;
  m_headAngle = 0.0f;
  m_x += JUMP_DISTANCE * std::sin(Rad(m_heading));
  m_z += JUMP_DISTANCE * std::cos(Rad(m_heading));
  m_status = "down";
  return true;
}

// New movement: a higher jump with a forward somersault around a point in
// the middle of the lamp (the flip transform sits between two opposite
// translations in the subgraph).
bool LuxorEngine::Somersault ()
{
  if (IsBusy() || !FitsOnStage(m_heading, JUMP_DISTANCE))
    return false;

  std::vector<MovementPtr> moves;
  if (m_status == "up")
    moves.push_back(StandDownMove(m_j));

  std::vector<MovementPtr> jump = JumpMoves(m_j, 48.0f);
  FullTurn(jump[1], jump[2], m_j.flip, Vec3{1.0f, 0.0f, 0.0f});
  moves.insert(moves.end(), jump.begin(), jump.end());
  Start(moves, false);

  m_x += JUMP_DISTANCE * std::sin(Rad(m_heading));
  m_z += JUMP_DISTANCE * std::cos(Rad(m_heading));
  m_status = "down";
  return true;
}

void LuxorEngine::Update (float dt)
{
  if (m_curr_anim && m_curr_anim->Advance(dt, m_reverse))
    m_curr_anim = nullptr;
}
