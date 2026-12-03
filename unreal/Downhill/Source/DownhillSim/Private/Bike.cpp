#include "DownhillSim.h"
#include "SimMath.h"
#include <utility>

namespace DownhillSim {
namespace {
constexpr double M=95, LoadProbe=3, LoadMin=0.5, LoadMax=1.6, LoadTau=0.15;
constexpr double Rho=1.2, CdA=0.36, PedalPower=500, PedalFmax=300, BoostAccel=6;
constexpr double HopSpeed=4.5, JumpBufferTime=0.15, CoyoteTime=0.1, Wheelbase=1.15;
constexpr double SteerMaxLow=0.5, SteerOverdemand=1.1, SteerSlew=2.5, SteerReturn=4, BrakeRamp=0.3;
constexpr double WashoutRatio=1.25, WashoutTime=0.3, WashoutMinSpeed=6;
constexpr double HeavyLandingVn=7, AirEps=0.05, ObstacleCrashSpeed=3;

double moveToward(double value, double target, double amount) {
    return value<target ? std::min(target,value+amount) : std::max(target,value-amount);
}
double timer(double value,double dt) { return value<=dt+1e-9 ? 0 : value-dt; }

double gradeAlongHeading(const Terrain& terrain,const Bike& b) {
    const double dx=std::sin(b.heading)*0.5, dz=-std::cos(b.heading)*0.5;
    return terrain.heightAt(b.x+dx,b.z+dz)-terrain.heightAt(b.x-dx,b.z-dz);
}
Point closestPoint(const Obstacle& o,double x,double z) {
    if (o.type!=ObstacleType::Log) return {o.x,o.z};
    const double dx=o.x2-o.x1,dz=o.z2-o.z1,lenSq=dx*dx+dz*dz;
    const double t=lenSq==0 ? 0 : std::clamp(((x-o.x1)*dx+(z-o.z1)*dz)/lenSq,0.0,1.0);
    return {o.x1+t*dx,o.z1+t*dz};
}
struct Footprint {
    Point closest;
    double dx,dz,distance,ex,q,contactDistance;
    bool ellipse,intersects;
};
Footprint footprint(const Obstacle& o,double x,double z) {
    const auto p=closestPoint(o,x,z);
    const double dx=x-p.x,dz=z-p.z,distance=std::hypot(dx,dz);
    const bool ellipse=o.hx>0 && o.hz>0;
    const double ex=ellipse ? o.hx+BikeRadius : 0;
    const double q=ellipse ? std::hypot(dx/ex,dz/(o.hz+BikeRadius)) : 0;
    const double contact=o.type==ObstacleType::Tree ? o.r+0.2 : BikeRadius+o.r;
    return {p,dx,dz,distance,ex,q,contact,ellipse,ellipse ? q<1 : distance<contact};
}
}
double obstacleClearance(const Obstacle& o,double x,double z) {
    const auto f=footprint(o,x,z);
    return f.ellipse ? (f.q>1 ? f.distance*(1-1/f.q) : 0) : std::max(0.0,f.distance-f.contactDistance);
}

Bike createBike(const Terrain& terrain,double x,double z,double heading) {
    Bike bike;
    bike.x=x;
    bike.z=z;
    bike.heading=heading;
    bike.lastGroundY=bike.y=terrain.heightAt(x,z);
    return bike;
}
void applyPickup(Bike& b,PickupType type) {
    if (type==PickupType::Coffee) {
        b.boostTime=CoffeeTime;
        b.boostTarget=std::clamp(2*b.v,16.0,36.0);
    } else {
        b.doubleJumpTime=EnergyTime;
    }
}
void stepBike(Bike& b,const Input& in,const Terrain& terrain,const std::vector<Obstacle>& obstacles,double dt) {
    const bool airborneAtStart=b.airborne, jumpPressed=in.jump && !b.jumpHeld;
    b.jumpHeld=in.jump;
    b.jumpBuffer=jumpPressed ? JumpBufferTime : timer(b.jumpBuffer,dt);
    b.groundedTimer=timer(b.groundedTimer,dt);
    b.heavyLanding=false;
    b.landingImpact=b.skid=0;
    b.foliageHit.reset();
    b.jumpCooldown=std::max(0.0,b.jumpCooldown-dt);
    b.boostTime=timer(b.boostTime,dt);
    b.doubleJumpTime=timer(b.doubleJumpTime,dt);
    if (b.crashed!=Crash::None) {
        b.boostTime=0;
        return;
    }

    const auto surface=terrain.surfaceAt(b.x,b.z);
    const double speed=std::max(b.v,1.0);
    const double deltaMax=std::min(SteerMaxLow,std::atan(SteerOverdemand*b.gripLimit.value_or(surface.mu*G)*Wheelbase/(speed*speed)));
    b.steer=std::clamp(moveToward(b.steer,in.steer*deltaMax,(in.steer==0 ? SteerReturn : SteerSlew)*dt),-deltaMax,deltaMax);
    const double brakeRate=in.brake ? 1/BrakeRamp : 2/BrakeRamp;
    b.brake=std::clamp(moveToward(b.brake,in.brake,brakeRate*dt),0.0,1.0);

    bool groundHop=false;
    if (b.jumpBuffer>0 && (!b.airborne || b.groundedTimer>0) && b.jumpCooldown<=0) {
        const double grade=gradeAlongHeading(terrain,b);
        b.vy=(b.airborne ? std::max(b.vy,0.0) : b.vy)+HopSpeed/std::sqrt(1+grade*grade);
        b.jumpCooldown=0.4;
        b.airborne=true;
        b.jumpBuffer=b.groundedTimer=0;
        groundHop=true;
    } else if (jumpPressed && airborneAtStart && b.doubleJumpTime>0 && !b.doubleJumpUsed && b.jumpCooldown<=0) {
        b.vy=std::max(b.vy,0.0)+3.5;
        b.doubleJumpUsed=b.doubleJumped=true;
        b.jumpCooldown=0.4;
        b.jumpBuffer=0;
    }
    if (!b.airborne) {
        const double grade=gradeAlongHeading(terrain,b), theta=std::atan(grade);
        const double cosTheta=std::cos(theta), sinTheta=std::sin(theta);
        const double forwardX=std::sin(b.heading),forwardZ=-std::cos(b.heading);
        const double h0=terrain.heightAt(b.x,b.z);
        const double hF=terrain.heightAt(b.x+LoadProbe*forwardX,b.z+LoadProbe*forwardZ);
        const double hB=terrain.heightAt(b.x-LoadProbe*forwardX,b.z-LoadProbe*forwardZ);
        const double curvature=((hF-2*h0+hB)/(LoadProbe*LoadProbe))/std::pow(1+grade*grade,1.5);
        const double loadRaw=std::clamp((G*cosTheta+b.v*b.v*curvature)/(G*cosTheta),LoadMin,LoadMax);
        b.load+=(loadRaw-b.load)*(1-std::exp(-dt/LoadTau));
        const double rightX=std::cos(b.heading), rightZ=std::sin(b.heading);
        const double cross=(terrain.heightAt(b.x+rightX,b.z+rightZ)-terrain.heightAt(b.x-rightX,b.z-rightZ))/2;
        const double phi=std::atan(cross), gRight=-G*std::sin(phi);
        const double grip=surface.mu*G*cosTheta*std::cos(phi)*b.load;
        b.gripLimit=grip;
        const double brakeDemand=b.brake*grip, drag=(0.5*Rho*CdA*b.v*b.v)/M;
        const double pedalForce=std::min(PedalFmax,PedalPower/std::max(b.v,0.1));
        const double boost=b.boostTime>0 && b.v<b.boostTarget && !in.brake ? BoostAccel : 0;
        const double acceleration=-G*sinTheta-surface.crr*G*cosTheta*(b.v>0 ? 1 : 0)-drag+
                                  (in.throttle ? pedalForce/M : 0)-brakeDemand+boost;
        b.aLong=acceleration;
        const double aReq=(b.v*b.v*std::tan(b.steer))/Wheelbase, tyreNeed=aReq-gRight;
        const double demandedLat=std::abs(tyreNeed);
        const double availableLat=std::sqrt(std::max(0.0,grip*grip-brakeDemand*brakeDemand));
        const double lateralRatio=demandedLat/std::max(availableLat,1e-6);
        const double steerRatio=std::abs(aReq)/std::max(availableLat,1e-6);
        b.slipping=demandedLat>availableLat+1e-9;
        const double achieved=b.slipping ? sign(tyreNeed)*availableLat+gRight : aReq;
        if (b.slipping && std::abs(aReq)>availableLat && steerRatio>WashoutRatio && b.v>WashoutMinSpeed)
            b.slipTimer+=dt;
        else
            b.slipTimer=std::max(0.0,b.slipTimer-2*dt);
        b.aLat=std::abs(achieved);
        b.aLatSigned=achieved;
        const double lateralSkid=std::clamp((lateralRatio-0.8)/(WashoutRatio-0.8),0.0,1.0);
        const double brakeGripRatio=brakeDemand/std::max(grip,1e-6);
        const double brakingSkid=b.v>3 ? std::clamp((brakeGripRatio-0.85)/0.15,0.0,1.0) : 0;
        b.skid=std::max(lateralSkid,brakingSkid);
        if (b.slipTimer>WashoutTime) b.crashed=Crash::Washout;

        const double yawRate=b.v<0.5 ? (b.v*std::tan(b.steer))/Wheelbase : achieved/std::max(b.v,0.5);
        b.heading+=yawRate*dt;
        b.v=std::max(0.0,b.v+acceleration*dt);
        b.x+=std::sin(b.heading)*b.v*dt;
        b.z-=std::cos(b.heading)*b.v*dt;
        const double ground=terrain.heightAt(b.x,b.z);
        const double yCandidate=b.y+b.vy*dt-0.5*G*dt*dt;
        if (yCandidate>ground+AirEps) {
            b.airborne=true;
            b.y=yCandidate;
            b.vy-=G*dt;
        } else {
            b.y=ground;
            b.vy=(ground-h0)/dt;
        }
        b.lastGroundY=ground;
    } else {
        b.aLong=-(0.5*Rho*CdA*b.v*b.v)/M;
        b.aLat=b.aLatSigned=0;
        b.slipping=false;
        b.slipTimer=std::max(0.0,b.slipTimer-2*dt);
        b.v=std::max(0.0,b.v+b.aLong*dt);
        b.x+=std::sin(b.heading)*b.v*dt;
        b.z-=std::cos(b.heading)*b.v*dt;
        b.vy-=G*dt;
        b.y+=b.vy*dt;
        const double ground=terrain.heightAt(b.x,b.z);
        if (b.y<=ground) {
            const double grade=gradeAlongHeading(terrain,b);
            const double slopeVy=b.v*grade;
            b.landingImpact=-(b.vy-slopeVy)/std::sqrt(1+grade*grade);
            b.heavyLanding=b.landingImpact>=HeavyLandingVn;
            b.y=b.lastGroundY=ground;
            b.vy=slopeVy;
            b.airborne=b.doubleJumpUsed=b.doubleJumped=false;
        }
    }
    if (!b.airborne) b.groundedTimer=0;
    else if (!airborneAtStart && !groundHop) b.groundedTimer=CoyoteTime;
    if (!b.airborne) b.lean+=(std::atan2(b.aLatSigned,G)-b.lean)*(1-std::exp(-8*dt));
    if (terrain.surfaceAt(b.x,b.z).outOfBounds) b.crashed=Crash::OffCourse;

    if (b.crashed==Crash::None) {
        std::vector<std::size_t> current;
        for (std::size_t i=0; i<obstacles.size(); ++i) {
            const auto& o=obstacles[i];
            if (std::abs(o.z-b.z)>=6) continue;
            const auto f=footprint(o,b.x,b.z);
            if (o.type==ObstacleType::Tree && f.distance>=f.contactDistance && f.distance<std::min(1.6,o.foliageRadius)) {
                current.push_back(i);
                if (std::find(b.foliageTrees.begin(),b.foliageTrees.end(),i)==b.foliageTrees.end())
                    b.foliageHit=Point{b.x,b.z};
                continue;
            }
            if (!f.intersects || b.y-terrain.heightAt(f.closest.x,f.closest.z)>=o.h) continue;
            if (b.v>ObstacleCrashSpeed) {
                switch (o.type) {
                case ObstacleType::Tree: b.crashed=Crash::Tree; break;
                case ObstacleType::Rock: b.crashed=Crash::Rock; break;
                case ObstacleType::Stump: b.crashed=Crash::Stump; break;
                case ObstacleType::Log: b.crashed=Crash::Log; break;
                }
                break;
            }
            if (f.ellipse) {
                const double k=1/std::max(f.q,1e-9);
                b.x=f.closest.x+(f.q<=1e-9 ? f.ex : f.dx*k);
                b.z=f.closest.z+(f.q<=1e-9 ? 0 : f.dz*k);
            } else {
                b.x=f.closest.x+(f.distance>1e-9 ? f.dx/f.distance : 1)*f.contactDistance;
                b.z=f.closest.z+(f.distance>1e-9 ? f.dz/f.distance : 0)*f.contactDistance;
            }
            b.v=0;
        }
        b.foliageTrees=std::move(current);
    } else b.foliageTrees.clear();
    if (b.crashed!=Crash::None) b.boostTime=0;
    if (b.airborne || b.crashed!=Crash::None) b.skid=0;
}
}
