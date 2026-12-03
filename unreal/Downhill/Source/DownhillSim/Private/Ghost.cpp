#include "DownhillSim.h"
#include "SimMath.h"
#include <cstdlib>

namespace DownhillSim {
namespace {
GhostFrame lerp(const GhostFrame& a,const GhostFrame& b,double t) {
    GhostFrame out{};
    for (std::size_t i=0; i<out.size(); ++i) {
        double delta=b[i]-a[i];
        if (i==3) delta=std::fmod(std::fmod(delta+Pi,2*Pi)+2*Pi,2*Pi)-Pi;
        out[i]=a[i]+delta*t;
    }
    return out;
}
GhostFrame roundFrame(GhostFrame frame) {
    for (auto& v : frame) v=std::floor(v*100+0.5)/100;
    return frame;
}
}

GhostRecorder::GhostRecorder(double interval) : data{interval,{}} {
    if (!std::isfinite(interval) || interval<=0) std::abort();
}
void GhostRecorder::reset() {
    data.frames.clear();
    previousTime.reset();
}
void GhostRecorder::sample(double time,const Bike& bike) {
    if (!std::isfinite(time)) return;
    const GhostFrame frame{bike.x,bike.y,bike.z,bike.heading,bike.lean};
    if (!previousTime || time<*previousTime) {
        data.frames={roundFrame(frame)};
        nextSampleTime=time+data.dt;
    } else {
        while (nextSampleTime<=time) {
            const double span=time-*previousTime;
            const double t=span>0 ? (nextSampleTime-*previousTime)/span : 0;
            data.frames.push_back(roundFrame(lerp(previousFrame,frame,t)));
            nextSampleTime+=data.dt;
        }
    }
    previousTime=time;
    previousFrame=frame;
}

std::optional<GhostFrame> sampleGhost(const Ghost& ghost,double time) {
    if (!std::isfinite(time) || time<0 || !std::isfinite(ghost.dt) || ghost.dt<=0 || ghost.frames.empty())
        return std::nullopt;
    const double pos=time/ghost.dt;
    const auto last=ghost.frames.size()-1;
    if (pos>static_cast<double>(last)) return std::nullopt;
    const auto lower=static_cast<std::size_t>(pos);
    return lerp(ghost.frames[lower],ghost.frames[std::min(lower+1,last)],pos-static_cast<double>(lower));
}

std::optional<double> ghostTimeAtZ(const Ghost& ghost,double z) {
    if (ghost.frames.empty() || !std::isfinite(ghost.dt) || ghost.dt<=0 || !std::isfinite(z)) return std::nullopt;
    if (ghost.frames.front()[2]<=z) return 0;
    for (std::size_t i=1; i<ghost.frames.size(); ++i) {
        const double a=ghost.frames[i-1][2],b=ghost.frames[i][2];
        if (!std::isfinite(a) || !std::isfinite(b)) return std::nullopt;
        if (a>z && b<=z) return (static_cast<double>(i-1)+(a-z)/(a-b))*ghost.dt;
    }
    return std::nullopt;
}
std::optional<double> splitDelta(double runTime,double bestTime) {
    if (!std::isfinite(runTime) || !std::isfinite(bestTime)) return std::nullopt;
    return runTime-bestTime;
}
bool validSplits(const std::vector<double>& times,std::size_t count) {
    return times.size()==count && std::all_of(times.begin(),times.end(),[](double t){return std::isfinite(t);});
}
}
