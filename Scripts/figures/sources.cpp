// traces the data for sources.py: ./sources <directory for the csv files>
#include <rayx/rayx.h>
#include <cstdio>
#include <cmath>
#include <filesystem>
#include <fstream>
using namespace rayx;
static Rays run(const Beamline& b){ return Tracer(DeviceConfig(DeviceType::Cpu)).trace(b, TraceParams{.seed=1,.traceMode=TraceModeSequential{},.objectRecordMask={},.attrRecordMask=RayAttrMask::All,.maxBatchSize=std::nullopt}); }
static PointSource pt(int n){ PointSource s{}; s.globalTransform=glm::dmat4(1.0); s.numRays=n; s.rayOrigin={0.0,0.0,0.0}; s.rayAngle={0.0,0.0}; s.rayEnergy=1000.0; s.polarization={1.0,0.0}; return s; }
static SurfaceElement screen(double z){ glm::dmat4 m(1.0); m[1]=glm::dvec4(0,0,-1,0); m[2]=glm::dvec4(0,1,0,0); m[3]=glm::dvec4(0,0,z,1); return SurfaceElement{m,UnlimitedArea{},FlatCurvature{},SlopeError{0,0},DetectorBehavior{}}; }
static double psi(const Rays& r,int i){return std::asin(-r.directionY[i]);}
int main(int argc, char** argv){
  if (argc > 1) std::filesystem::current_path(argv[1]);
  using W=WeightedValuesDistribution;
  { std::ofstream f("spots.csv"); auto s=pt(400); s.rayAngle={UniformDistribution{0,1e-3},UniformDistribution{0,1e-3}};
    ProductSource q{}; q.globalTransform=glm::dmat4(1.0); q.numRaysPerCombination=1; q.rayOrigin={0.0,0.0,0.0}; LinSpaceDistribution l{std::nullopt,-0.5e-3,0.5e-3,20}; q.rayAngle={l,l}; q.rayEnergy=1000.0; q.polarization={1.0,0.0};
    int k=0; for(const Source& src: {Source(s),Source(q)}){ auto r=run({{std::visit([](auto&x)->Object{return x;},src),screen(1000)}}); for(int i=0;i<r.size();i++) if(r.objectId[i]==1) f<<k<<","<<r.positionX[i]<<","<<r.positionZ[i]<<"\n"; k++; } }
  { std::ofstream f("dists.csv"); Distribution d[4]={UniformDistribution{0,2},GaussianDistribution{0,0.5},W{{-1,0,0.5,1},W::Weighted{{1,3,2,1},false}},W{{-1,0,0.5,1},W::Weighted{{1,3,2,1},true}}};
    for(int k=0;k<4;k++){ auto s=pt(40000); s.rayOrigin[0]=d[k]; auto r=run({{s}}); for(int i=0;i<r.size();i++) f<<k<<","<<r.positionX[i]<<"\n"; } }
  { std::ofstream f("dipole.csv"); int k=0; for(auto o:{ElectronEnergyOrientation::Clockwise,ElectronEnergyOrientation::Counterclockwise}) for(double y:{0.1,1.0,4.0}){ auto r=run({{DipoleSource{.globalTransform=glm::dmat4(1.0),.numRays=150000,.bendingRadius=4.35,.electronEnergyOrientation=o,.width=0,.height=0,.electronEnergy=1.7,.criticalEnergy=2.505,.photonEnergy=y*2505,.verticalElectronBeamDivergence=0,.energySpread=0,.horizontalDivergence=1e-3}}}); for(int i=0;i<r.size();i++){auto ex=r.electricFieldX[i],ey=r.electricFieldY[i];double I=std::norm(ex)+std::norm(ey); f<<k<<","<<y<<","<<1e3*psi(r,i)<<","<<2*std::imag(std::conj(ex)*ey)/I<<"\n";} k++; } }
}
