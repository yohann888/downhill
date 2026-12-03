#include "DownhillSim.h"
#include "SimMath.h"
#include <cstdlib>

namespace DownhillSim {
namespace {
constexpr double Trunk[]{0.32,0.15}, Canopy[]{2.64,2};
bool excludesKicker(double s) {
    return std::any_of(Terrain::Kickers.begin(),Terrain::Kickers.end(),
                       [s](double k){ return s >= k-25 && s <= k+15; });
}
void setTreeSize(Obstacle& o, int variant, double scale) {
    o.treeVariant = variant;
    o.treeScale = scale;
    o.r = Trunk[variant]*scale;
    o.foliageRadius = std::min(1.6,Canopy[variant]*scale);
}
void sortObstacles(std::vector<Obstacle>& obstacles) {
    std::stable_sort(obstacles.begin(),obstacles.end(),[](const auto& a,const auto& b){ return a.z>b.z; });
}
}

void updateMovingObstacles(std::vector<Obstacle>& obstacles, double time) {
    for (auto& o : obstacles) {
        if (!o.walk) continue;
        const double angle = time*o.walk->speed+o.walk->phase;
        o.x = o.baseX+o.walk->amp*std::sin(angle);
        o.dir = std::cos(angle) < 0 ? -1 : 1;
    }
}

std::vector<Obstacle> createObstacles(const Terrain& terrain, std::uint32_t seed) {
    Random random(seed), treeScaleRandom(41);
    std::vector<Obstacle> obstacles;
    for (const double side : {-1.0,1.0}) {
        for (double s=70; s<=CourseLength-40; s+=18+random.next()*12) {
            const double z=-s, hw=terrain.halfWidth(z);
            Obstacle o{ObstacleType::Tree};
            o.x=terrain.centerX(z)+side*(hw+0.7+random.next()*5.5);
            o.z=z;
            o.h=10;
            random.next();
            o.rot=random.next()*Pi*2;
            obstacles.push_back(o);
        }
    }
    for (double s=60; s<=CourseLength-30;) {
        const double density=(s-60)/(CourseLength-90);
        s+=(40-density*25)*(0.65+random.next()*0.7);
        if (s>CourseLength-30) break;
        if (excludesKicker(s)) continue;
        const double z=-s, hw=terrain.halfWidth(z);
        constexpr ObstacleType types[]{ObstacleType::Rock,ObstacleType::Stump,ObstacleType::Log};
        Obstacle o{types[static_cast<int>(random.next()*3)]};
        const bool rock=o.type==ObstacleType::Rock, log=o.type==ObstacleType::Log;
        o.r=rock ? (0.4+random.next()*0.5)*1.5 : log ? 0.2 : 0.3;
        const double length=log ? 1+random.next()*0.8 : 0;
        const double minOffset=std::max(0.0,1.6+o.r+length/2-hw);
        const double maxOffset=std::max(minOffset,hw-o.r-length/2-0.15);
        const double offset=minOffset+random.next()*(maxOffset-minOffset);
        o.x=terrain.centerX(z)+(random.next()<0.5 ? -1 : 1)*offset;
        o.z=z;
        o.h=rock ? 0.629841*2*std::max(o.r,0.4) : log ? 0.4 : 0.5;
        o.rot=random.next()*Pi*2;
        if (rock) {
            o.hx=std::max(o.r,0.4);
            o.hz=o.hx*(13289.0/32767);
        }
        if (log) {
            o.x1=o.x-length/2;
            o.z1=z+(random.next()-0.5)*0.2;
            o.x2=o.x+length/2;
            o.z2=z-(random.next()-0.5)*0.2;
        }
        obstacles.push_back(o);
    }
    sortObstacles(obstacles);
    int treeIndex=0;
    for (auto& o : obstacles)
        if (o.type==ObstacleType::Tree) setTreeSize(o,treeIndex++%2,0.9+treeScaleRandom.next()*0.5);

    Random outer(seed^0x5bd1e995u);
    for (const double side : {-1.0,1.0}) {
        for (double s=70; s<=CourseLength-40; s+=12+outer.next()*10) {
            const double z=-s, hw=terrain.halfWidth(z);
            const double x=terrain.centerX(z)+side*(hw+7+outer.next()*15);
            if (terrain.pathWeightAt(x,z)>0) continue;
            const bool near=std::any_of(terrain.paths().begin(),terrain.paths().end(),[&](const auto& path) {
                if (path.side!=side || s<path.s-10 || s>path.s+45) return false;
                const double offset=16*(1-smoothstep(path.s,path.s+45,s));
                return std::abs(x-(terrain.centerX(z)+side*(hw+offset)))<3;
            });
            if (near) continue;
            Obstacle o{ObstacleType::Tree};
            o.x=x;
            o.z=z;
            o.h=10;
            const int variant=static_cast<int>(outer.next()*2);
            setTreeSize(o,variant,0.9+outer.next()*0.5);
            o.rot=outer.next()*Pi*2;
            obstacles.push_back(o);
        }
    }
    for (auto& o : obstacles) {
        if (o.type!=ObstacleType::Rock) continue;
        const double center=terrain.centerX(o.z), hw=terrain.halfWidth(o.z);
        const double minX=center-hw+o.r+0.3, maxX=center+hw-o.r-0.3;
        const double amp=std::max(0.0,(maxX-minX)/2);
        o.baseX=(minX+maxX)/2;
        o.walk=Walk{amp,0.9/std::max(amp,0.5),random.next()*Pi*2};
    }
    sortObstacles(obstacles);
    updateMovingObstacles(obstacles,0);
    return obstacles;
}

std::vector<Pickup> createPickups(const Terrain& terrain, const std::vector<Obstacle>& obstacles) {
    const auto clear=[&](double s) {
        return !excludesKicker(s) && std::none_of(obstacles.begin(),obstacles.end(),[s](const auto& o) {
            return o.type!=ObstacleType::Tree && std::abs(o.z+s)<6;
        });
    };
    constexpr std::array<double,4> fractions{0.1,0.29,0.48,0.66};
    std::vector<Pickup> pickups;
    for (std::size_t i=0; i<fractions.size(); ++i) {
        const double desired=CourseLength*fractions[i];
        std::optional<double> s;
        for (int offset=0; offset<=40 && !s; offset+=2)
            if (clear(desired+offset)) s=desired+offset;
        for (int offset=2; offset<=40 && !s; offset+=2)
            if (clear(desired-offset)) s=desired-offset;
        if (!s) std::abort();
        pickups.push_back({i%2==0 ? PickupType::Energy : PickupType::Coffee,terrain.centerX(-*s),-*s,*s});
    }
    return pickups;
}
}
