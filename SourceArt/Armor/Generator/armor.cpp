#include <fbxsdk.h>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <vector>
#include <string>
#include <map>
#include <stdexcept>
using namespace fbxsdk;
void require(bool ok,const char* msg){if(!ok) throw std::runtime_error(msg);}
int run(int argc,char** argv){
 require(argc>=4,"usage: asset.fbx dump source.mesh OR asset.fbx build model.mesh output.fbx");
 auto mgr=FbxManager::Create(); auto ios=FbxIOSettings::Create(mgr,IOSROOT);mgr->SetIOSettings(ios);auto scene=FbxScene::Create(mgr,"");
 auto imp=FbxImporter::Create(mgr,"");require(imp->Initialize(argv[1],-1,ios)&&imp->Import(scene),"FBX import failed");imp->Destroy();
 require(scene->GetSrcObjectCount<FbxMesh>()==1,"one mesh required");
 auto m=scene->GetSrcObject<FbxMesh>(0);auto node=m->GetNode();auto skin=static_cast<FbxSkin*>(m->GetDeformer(0,FbxDeformer::eSkin));
 require(skin!=nullptr,"no skin");std::map<std::string,FbxCluster*> bones;
 for(int i=0;i<skin->GetClusterCount();i++){auto c=skin->GetCluster(i);bones[c->GetLink()->GetName()]=c;}
 if(std::string(argv[2])=="dump"){
  std::ofstream out(argv[3]);out<<std::setprecision(9);FbxStringList names;m->GetUVSetNames(names);
  for(int i=0;i<m->GetControlPointsCount();i++){auto p=m->GetControlPointAt(i);out<<"v "<<p[0]<<" "<<p[1]<<" "<<p[2]<<"\n";}
  for(int i=0;i<m->GetPolygonCount();i++){
   require(m->GetPolygonSize(i)==3,"expected triangulated mesh");out<<"f";
   for(int k=0;k<3;k++)out<<" "<<m->GetPolygonVertex(i,k);
   for(int k=0;k<3;k++){FbxVector2 p(0.5,0.5);bool bad=false;if(names.GetCount())m->GetPolygonVertexUV(i,k,names[0],p,bad);out<<" "<<p[0]<<" "<<p[1];}
   for(int k=0;k<3;k++){FbxVector4 n(0,0,1);m->GetPolygonVertexNormal(i,k,n);out<<" "<<n[0]<<" "<<n[1]<<" "<<n[2];}
   out<<"\n";
  }
  for(const auto& it:bones){auto c=it.second;for(int i=0;i<c->GetControlPointIndicesCount();i++){out<<"w "<<it.first<<" "<<c->GetControlPointIndices()[i]<<" "<<c->GetControlPointWeights()[i]<<"\n";}}
  std::cout<<m->GetControlPointsCount()<<" vertices "<<m->GetPolygonCount()<<" triangles "<<bones.size()<<" bones";auto tr=node->EvaluateGlobalTransform();for(int i=0;i<4;i++){std::cout<<"\n";for(int j=0;j<4;j++)std::cout<<tr.Get(i,j)<<" ";}
 }else{
  require(std::string(argv[2])=="build"&&argc==5,"unexpected mode");
  // Preserve the node and bind pose. Replace the mesh and create fresh clusters so
  // old topology and old indices cannot survive inside the skin.
  auto n=FbxMesh::Create(scene,m->GetName());auto ns=FbxSkin::Create(scene,"WearableSkin");
  std::map<std::string,FbxCluster*> ncl;for(const auto& ib:bones){auto c=ib.second;auto k=FbxCluster::Create(scene,ib.first.c_str());k->SetLink(c->GetLink());k->SetLinkMode(c->GetLinkMode());FbxAMatrix a,b;c->GetTransformMatrix(a);c->GetTransformLinkMatrix(b);k->SetTransformMatrix(a);k->SetTransformLinkMatrix(b);ns->AddCluster(k);ncl[ib.first]=k;}
  n->AddDeformer(ns);n->CreateLayer();
  auto uv=n->CreateElementUV("UVMap");uv->SetMappingMode(FbxLayerElement::eByPolygonVertex);uv->SetReferenceMode(FbxLayerElement::eDirect);
  auto normals=n->CreateElementNormal();normals->SetMappingMode(FbxLayerElement::eByPolygonVertex);normals->SetReferenceMode(FbxLayerElement::eDirect);
  auto smoothing=n->CreateElementSmoothing();smoothing->SetMappingMode(FbxLayerElement::eByPolygon);smoothing->SetReferenceMode(FbxLayerElement::eDirect);
  auto layerMat=n->CreateElementMaterial();layerMat->SetMappingMode(FbxLayerElement::eAllSame);layerMat->SetReferenceMode(FbxLayerElement::eIndexToDirect);layerMat->GetIndexArray().Add(0);
  std::ifstream in(argv[3]);require(in.good(),"input model unavailable");std::string code;
  while(in>>code){if(code=="v"){double x,y,z;int ninf;in>>x>>y>>z>>ninf;int id=n->GetControlPointsCount();n->SetControlPointAt(FbxVector4(x,y,z),id);for(int i=0;i<ninf;i++){std::string bone;double strength;in>>bone>>strength;require(ncl.count(bone)>0,"unknown bone");ncl.at(bone)->AddControlPointIndex(id,strength);}}
   else if(code=="f"){int ids[3];double st[6],nn[9];for(auto& i:ids)in>>i;for(auto& p:st)in>>p;for(auto& p:nn)in>>p;require(!in.fail(),"invalid triangle");n->BeginPolygon(0,-1,-1,false);for(int k=0;k<3;k++){n->AddPolygon(ids[k]);uv->GetDirectArray().Add(FbxVector2(st[2*k],st[2*k+1]));normals->GetDirectArray().Add(FbxVector4(nn[3*k],nn[3*k+1],nn[3*k+2]));}n->EndPolygon();smoothing->GetDirectArray().Add(1);}else throw std::runtime_error("unexpected record");}
  node->SetNodeAttribute(n);m->Destroy();
  auto ex=FbxExporter::Create(mgr,"");require(ex->Initialize(argv[4],-1,ios)&&ex->Export(scene),"FBX write failed");ex->Destroy();
 }
 mgr->Destroy();return 0;
}
int main(int argc,char** argv){try{return run(argc,argv);}catch(const std::exception& e){std::cerr<<e.what();return 1;}}
