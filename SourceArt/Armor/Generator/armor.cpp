#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fbxsdk.h>
#include <fstream>
#include <limits>
#include <string>
#include <vector>
using namespace fbxsdk;
int main(int argc, char **argv) {
  if (argc < 4 ||
      (std::string(argv[2]) != "dump" && std::string(argv[2]) != "merge") ||
      (std::string(argv[2]) == "merge" && argc != 5)) {
    std::fprintf(stderr, "Usage: armor source.fbx dump data.base OR armor "
                         "source.fbx merge additions.add result.fbx\n");
    return 1;
  }
  auto mgr = FbxManager::Create();
  auto ios = FbxIOSettings::Create(mgr, IOSROOT);
  mgr->SetIOSettings(ios);
  auto scene = FbxScene::Create(mgr, "");
  auto imp = FbxImporter::Create(mgr, "");
  if (!imp->Initialize(argv[1], -1, ios) || !imp->Import(scene)) {
    puts(imp->GetStatus().GetErrorString());
    return 2;
  }
  imp->Destroy();
  if (scene->GetSrcObjectCount<FbxMesh>() != 1)
    return 3;
  auto m = scene->GetSrcObject<FbxMesh>(0);
  auto node = m->GetNode();
  auto trans = node->EvaluateGlobalTransform();
  auto skin = (FbxSkin *)m->GetDeformer(0, FbxDeformer::eSkin);
  printf("N=%d faces=%d mesh=%s bones=%d\n", m->GetControlPointsCount(),
         m->GetPolygonCount(), m->GetName(), skin->GetClusterCount());
  for (int i = 0; i < 4; i++) {
    for (int j = 0; j < 4; j++)
      printf("%f ", trans.Get(i, j));
    puts("");
  }
  FbxVector4 bmin(1e6, 1e6, 1e6), bmax(-1e6, -1e6, -1e6);
  for (int i = 0; i < m->GetControlPointsCount(); i++) {
    auto v = m->GetControlPointAt(i);
    for (int j = 0; j < 3; j++) {
      bmin[j] = std::min(bmin[j], v[j]);
      bmax[j] = std::max(bmax[j], v[j]);
    }
  }
  for (int i = 0; i < 3; i++)
    printf("axis%d %f..%f\n", i, bmin[i], bmax[i]);
  for (int i = 0; i < skin->GetClusterCount(); i++)
    printf("%s ", skin->GetCluster(i)->GetLink()->GetName());
  puts("");
  auto c = m->GetElementVertexColor(0);
  auto n = m->GetElementNormal(0);
  auto uv = m->GetElementUV(0);
  printf("colors %d %d %d %d normal %d %d UV %d %d\n", c->GetMappingMode(),
         c->GetReferenceMode(), c->GetDirectArray().GetCount(),
         c->GetIndexArray().GetCount(), n->GetMappingMode(),
         n->GetReferenceMode(), uv->GetMappingMode(), uv->GetReferenceMode());
  if (argc > 2 && std::string(argv[2]) == "dump") {
    std::ofstream out(argv[3]);
    for (int i = 0; i < m->GetControlPointsCount(); i++) {
      auto v = m->GetControlPointAt(i);
      out << "v " << v[0] << " " << v[1] << " " << v[2] << "\n";
    }
    for (int f = 0; f < m->GetPolygonCount(); f++) {
      if (m->GetPolygonSize(f) != 3)
        return 5;
      auto col = c->GetDirectArray().GetAt(c->GetIndexArray()[3 * f]);
      out << "f " << m->GetPolygonVertex(f, 0) << " "
          << m->GetPolygonVertex(f, 1) << " " << m->GetPolygonVertex(f, 2)
          << " " << col.mRed << " " << col.mGreen << " " << col.mBlue << "\n";
    }
    for (int j = 0; j < skin->GetClusterCount(); j++) {
      auto k = skin->GetCluster(j);
      for (int i = 0; i < k->GetControlPointIndicesCount(); i++)
        out << "w " << k->GetLink()->GetName() << " "
            << k->GetControlPointIndices()[i] << " "
            << k->GetControlPointWeights()[i] << "\n";
    }
  }
  if (argc > 2 && std::string(argv[2]) == "merge") {
    int offset = m->GetControlPointsCount();
    std::ifstream in(argv[3]);
    if (!in)
      return 7;
    std::string code;
    while (in >> code) {
      if (code == "v") {
        double x, y, z;
        int count;
        in >> x >> y >> z >> count;
        int id = m->GetControlPointsCount();
        m->SetControlPointAt(FbxVector4(x, y, z), id);
        for (int influence = 0; influence < count; influence++) {
          std::string bone;
          double strength;
          in >> bone >> strength;
          bool found = false;
          for (int j = 0; j < skin->GetClusterCount(); j++) {
            auto k = skin->GetCluster(j);
            if (bone == k->GetLink()->GetName()) {
              k->AddControlPointIndex(id, strength);
              found = true;
              break;
            }
          }
          if (!found)
            return 6;
        }
      } else if (code == "f") {
        int ids[3];
        double r, g, b;
        in >> ids[0] >> ids[1] >> ids[2] >> r >> g >> b;
        for (int &id : ids)
          id += offset;
        auto p = m->GetControlPointAt(ids[0]);
        auto q = m->GetControlPointAt(ids[1]);
        auto s = m->GetControlPointAt(ids[2]);
        auto norm = (q - p).CrossProduct(s - p);
        if (norm.Length() < 1e-10)
          return 9;
        norm.Normalize();
        int ci = c->GetDirectArray().Add(FbxColor(r, g, b));
        int ni = n->GetDirectArray().Add(norm);
        m->BeginPolygon(-1, -1, -1, false);
        for (int j = 0; j < 3; j++) {
          m->AddPolygon(ids[j]);
          n->GetIndexArray().Add(ni);
          c->GetIndexArray().Add(ci);
          uv->GetIndexArray().Add(0);
        }
        m->EndPolygon();
      } else
        return 10;
    }
    // Original FBXs use polygon smoothing groups. Fully separate new chamfers.
    auto sm = m->GetElementSmoothing(0);
    if (sm && sm->GetMappingMode() == FbxLayerElement::eByPolygon &&
        sm->GetReferenceMode() == FbxLayerElement::eDirect) {
      while (sm->GetDirectArray().GetCount() < m->GetPolygonCount())
        sm->GetDirectArray().Add(0);
    }
    auto ex = FbxExporter::Create(mgr, "");
    if (!ex->Initialize(argv[4], -1, ios) || !ex->Export(scene)) {
      puts(ex->GetStatus().GetErrorString());
      return 8;
    }
    ex->Destroy();
  }

  mgr->Destroy();
  return 0;
}
