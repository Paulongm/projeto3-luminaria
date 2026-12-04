#include "luxor.h"
#include "mesh.h"
#include "transform.h"

// height (lamp units) of the somersault axis above the base
static const float FLIP_PIVOT = 28.0f;

Luxor::Luxor (WGPUDevice device)
{
  MeshPtr base_a = Mesh::Make(device, "../meshes/luxor/base_a.msh");
  MeshPtr base_b = Mesh::Make(device, "../meshes/luxor/base_b.msh");
  MeshPtr haste1 = Mesh::Make(device, "../meshes/luxor/haste1.msh");
  MeshPtr haste2 = Mesh::Make(device, "../meshes/luxor/haste2.msh");
  MeshPtr haste3_a = Mesh::Make(device, "../meshes/luxor/haste3_a.msh");
  MeshPtr haste3_b = Mesh::Make(device, "../meshes/luxor/haste3_b.msh");
  MeshPtr cupula_a = Mesh::Make(device, "../meshes/luxor/cupula_a.msh");
  MeshPtr cupula_b = Mesh::Make(device, "../meshes/luxor/cupula_b.msh");
  MeshPtr lampada = Mesh::Make(device, "../meshes/luxor/lampada.msh");
  m_red = PhongMaterial::Make(0.80f, 0.03f, 0.03f);
  m_white = PhongMaterial::Make(1.0f, 0.95f, 0.80f);

  LuxorJoints j = {Transform::Make(), Transform::Make(), Transform::Make(), Transform::Make(),
                   Transform::Make(), Transform::Make(), Transform::Make(), Transform::Make(),
                   Transform::Make(), Transform::Make()};
  // the somersault turns around a point in the middle of the lamp
  TransformPtr toPivot = Transform::Make();
  toPivot->Translate(0.0f, FLIP_PIVOT, 0.0f);
  TransformPtr fromPivot = Transform::Make();
  fromPivot->Translate(0.0f, -FLIP_PIVOT, 0.0f);

  m_light_node = Node::Make(j.lampada, {m_white}, {lampada});
  NodePtr head = Node::Make(j.neck, {                      // neck: head yaw
    Node::Make(j.cupula, {cupula_a, cupula_b}, {           // cupula: head pitch
      m_light_node
    })
  });
  NodePtr body = Node::Make(j.base, {base_a, base_b}, {
    Node::Make(j.haste1, {haste1}, {
      Node::Make(j.haste2, {haste2}, {
        Node::Make(j.haste3, {haste3_a, haste3_b}, {head})
      })
    })
  });
  // all: place and heading; spin: pirouette; flip (between pivots): somersault
  m_node = Node::Make(j.all, {m_red}, {
    Node::Make(j.spin, {
      Node::Make(toPivot, {
        Node::Make(j.flip, {
          Node::Make(fromPivot, {body})
        })
      })
    })
  });
  m_engine = LuxorEngine::Make(j);   // the engine mounts the pieces (Reset)
}

LuxorPtr Luxor::Make (WGPUDevice device)
{
  return LuxorPtr(new Luxor(device));
}

Luxor::~Luxor ()
{
}

NodePtr Luxor::GetNode ()
{
  return m_node;
}

NodePtr Luxor::GetLightNode ()
{
  return m_light_node;
}

LuxorEnginePtr Luxor::GetEngine ()
{
  return m_engine;
}

std::vector<PhongMaterialPtr> Luxor::GetMaterials ()
{
  return {m_red, m_white};
}
