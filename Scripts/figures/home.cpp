// traces the monochromator for home.py: ./home <directory for the csv file>
#include <rayx/rayx.h>
#include <cstdio>
#include <cmath>
#include <filesystem>
using namespace rayx; using V=glm::dvec3;
glm::dmat4 placed(V y,V z,V p){ return glm::dmat4(glm::dvec4(glm::cross(y,z),0),glm::dvec4(y,0),glm::dvec4(z,0),glm::dvec4(p,1)); }
V dir(double a){ return V(0,std::sin(a),std::cos(a)); }          // elevation a
V nrm(double a){ return V(0,std::cos(a),-std::sin(a)); }
int main(int argc, char** argv){ if (argc > 1) std::filesystem::current_path(argv[1]); double D=M_PI/180; 
 ProductSource s{}; s.numRaysPerCombination=1; s.rayOrigin={0.0,0.0,0.0}; s.rayAngle={0.0,LinSpaceDistribution{std::nullopt,-0.0075,0.0075,5}}; s.rayEnergy=ValuesDistribution{std::nullopt,{60.0,100.0,200.0}}; s.polarization={1.0,0.0};
 double g=12*D; V p1(0,0,200); double e1=2*g; // after the mirror
 V p2=p1+190.0*dir(e1); double lam=12.39842*1e-6, N=2400; double al=g; // grating faces down, grazing 12
 int m=1; double cb=std::cos(al)-lam*N; double be=std::acos(cb); printf("beta %g\n",be/D);
 // grating: normal points down-ish; surface direction elevation t = e1 - al
 double t=e1-al; auto G=placed(-nrm(t),dir(t),p2); double e2=t-be;
 V p3=p2+200.0*dir(e2), p4=p3+110.0*dir(e2);
 auto el=[](const char* name,glm::dmat4 M,double h,Behavior b){return Child{name,SurfaceElement{RectArea{40,h},FlatCurvature{},SlopeError{0,0},b},toPose(M)};};
 for(int o:{1}){ Beamline b{{{"source",s},el("mirror",placed(nrm(g),dir(g),p1),90,MirrorBehavior{materials::bulk::Au,{}}),el("grating",G,90,GratingBehavior{o*m,N,{}}),el("slit",placed(-dir(e2),nrm(e2),p3),130,SlitBehavior{RectArea{20,10},std::nullopt}),el("detector",placed(-dir(e2),nrm(e2),p4),70,DetectorBehavior{})}};
 auto r=Tracer(DeviceConfig(DeviceType::CpuSerial)).trace(b,TraceParams{1,TraceModeSequential{},std::nullopt,RayAttrMask::All,std::nullopt});
 FILE*f=fopen("monochromator.csv","w"); int n[5]={}; for(int i=0;i<r.size();i++){ n[r.objectId[i]]++; auto M=globalTransform(b.objects[r.objectId[i]]); auto P=M*glm::dvec4(r.positionX[i],r.positionY[i],r.positionZ[i],1); auto Q=M*glm::dvec4(r.directionX[i],r.directionY[i],r.directionZ[i],0); fprintf(f,"%d,%d,%g,%g,%g,%g,%g,%d\n",r.pathId[i],r.objectId[i],r.energy[i],P.y,P.z,Q.y,Q.z,(int)r.eventType[i]); } printf("order %d hits %d %d %d %d %d\n",o,n[0],n[1],n[2],n[3],n[4]); fclose(f);}
 for(V p:{p1,p2,p3,p4}) printf("%g %g\n",p.y,p.z); printf("t %g e2 %g\n",t/D,e2/D); }
