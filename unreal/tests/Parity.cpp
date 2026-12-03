#include "DownhillSim.h"

#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace DownhillSim;

namespace {
constexpr double Tolerance = 1e-8;

struct Row {
    std::istringstream input;
    unsigned line;
    unsigned& checks;
    [[noreturn]] void fail(const std::string& message) const {
        throw std::runtime_error("line " + std::to_string(line) + ": " + message);
    }
    std::string token() {
        std::string value;
        if (!(input >> value)) fail("missing field");
        return value;
    }
    double number() { return std::stod(token()); }
    void expect(double actual) { expect(std::optional<double>{actual}); }
    void expect(std::optional<double> actual) {
        const auto expected=token();
        ++checks;
        if (expected=="null" ? actual.has_value() : !actual || !(std::abs(*actual-std::stod(expected))<=Tolerance)) {
            std::ostringstream error;
            error.precision(17);
            error << "field " << checks << " expected " << expected << ", got ";
            if (actual) error << *actual; else error << "null";
            fail(error.str());
        }
    }
    void expect(const char* actual) {
        ++checks;
        const auto expected=token();
        if (expected!=actual) fail("expected "+expected+", got "+actual);
    }
};

const char* crashName(Crash crash) {
    switch (crash) {
    case Crash::None: return "-";
    case Crash::Washout: return "washout";
    case Crash::OffCourse: return "off-course";
    case Crash::Tree: return "tree";
    case Crash::Rock: return "rock";
    case Crash::Stump: return "stump";
    case Crash::Log: return "log";
    }
    return "unknown";
}
}

int main(int argc,char** argv) try {
    if (argc!=2) throw std::runtime_error("usage: DownhillSimTests <reference.tsv>");
    std::ifstream reference(argv[1]);
    if (!reference) throw std::runtime_error("cannot open reference trace");
    const Terrain terrain;
    auto obstacles=createObstacles(terrain);
    const auto pickups=createPickups(terrain,obstacles);
    std::vector<Obstacle> active;
    Bike bike;
    GhostRecorder recorder;
    double time=0;
    std::size_t oi=0, pi=0, ci=0, fi=0;
    unsigned checks=0, lines=0, ticks=0;
    for (std::string text; std::getline(reference,text);) {
        Row row{std::istringstream(text),++lines,checks};
        const auto kind=row.token();
        if (kind=="random") {
            Random rng(static_cast<std::uint32_t>(row.number()));
            for (int i=0; i<20; ++i) row.expect(rng.next());
        } else if (kind=="noise") {
            const double x=row.number(), z=row.number();
            row.expect(ValueNoise(1).at(x,z));
        } else if (kind=="course") {
            row.expect(terrain.totalDrop());
            row.expect(static_cast<double>(obstacles.size()));
        } else if (kind=="checkpoint") {
            const auto& cp=terrain.checkpoints().at(ci++);
            row.expect(cp.x); row.expect(cp.z); row.expect(cp.heading);
        } else if (kind=="terrain") {
            const double x=row.number(),z=row.number();
            const auto s=terrain.surfaceAt(x,z);
            row.expect(terrain.heightAt(x,z));
            row.expect(s.crr); row.expect(s.mu); row.expect(s.outOfBounds);
            row.expect(terrain.pathWeightAt(x,z));
        } else if (kind=="move") {
            updateMovingObstacles(obstacles,row.number());
            oi=0;
        } else if (kind=="obstacle") {
            const auto& o=obstacles.at(oi++);
            constexpr const char* names[]{"tree","rock","stump","log"};
            row.expect(names[static_cast<unsigned>(o.type)]);
            for (double v : {o.x,o.z,o.r,o.h,o.rot,o.treeScale,static_cast<double>(o.treeVariant),o.foliageRadius,
                            o.hx,o.hz,o.x1,o.z1,o.x2,o.z2,o.walk ? o.walk->amp : 0,o.walk ? o.walk->speed : 0,
                            o.walk ? o.walk->phase : 0,o.baseX,static_cast<double>(o.dir),
                            obstacleClearance(o,o.x+1.2,o.z+0.3)}) row.expect(v);
        } else if (kind=="pickup") {
            const auto& p=pickups.at(pi++);
            row.expect(p.type==PickupType::Energy ? "energy" : "coffee");
            row.expect(p.x); row.expect(p.z); row.expect(p.s); row.expect(p.taken);
        } else if (kind=="start") {
            const double x=row.number(),z=row.number(),heading=row.number();
            bike=createBike(terrain,x,z,heading);
            bike.v=row.number();
            active=row.number()!=0 ? obstacles : std::vector<Obstacle>{};
            recorder.reset();
            time=0;
        } else if (kind=="tick") {
            const Input input{row.number(),row.number(),row.number(),row.number()!=0};
            const auto power=row.token();
            if (power=="coffee") applyPickup(bike,PickupType::Coffee);
            if (power=="energy") applyPickup(bike,PickupType::Energy);
            updateMovingObstacles(active,time);
            stepBike(bike,input,terrain,active);
            time+=DT;
            recorder.sample(time,bike);
            ++ticks;
            const auto& b=bike;
            row.expect(crashName(b.crashed));
            for (double v : {b.x,b.y,b.z,b.heading,b.v,b.vy,double(b.airborne),double(b.heavyLanding),b.landingImpact,
                            b.steer,b.brake,b.lean,double(b.slipping),b.slipTimer,b.aLat,b.aLatSigned,b.aLong}) row.expect(v);
            row.expect(b.gripLimit);
            for (double v : {b.load,b.skid,b.jumpCooldown,b.doubleJumpTime,double(b.doubleJumpUsed),double(b.doubleJumped),
                            b.boostTime,b.boostTarget,b.jumpBuffer,double(b.jumpHeld),b.groundedTimer,b.lastGroundY}) row.expect(v);
        } else if (kind=="frames") {
            row.expect(static_cast<double>(recorder.ghost().frames.size()));
            fi=0;
        } else if (kind=="frame") {
            for (double v : recorder.ghost().frames.at(fi++)) row.expect(v);
        } else if (kind=="sample") {
            const auto sample=sampleGhost(recorder.ghost(),row.number());
            if (!sample) row.fail("expected a ghost sample");
            for (double v : *sample) row.expect(v);
        } else if (kind=="split") {
            const double z=row.number();
            row.expect(ghostTimeAtZ(recorder.ghost(),z));
        } else if (kind=="delta") {
            const double current=row.number(),best=row.number();
            row.expect(splitDelta(current,best));
        } else row.fail("unknown row "+kind);
        std::string extra;
        if (row.input >> extra) row.fail("extra field");
    }
    if (ticks==0 || !validSplits({12,34},2) || validSplits({12},2) ||
        validSplits({12,std::numeric_limits<double>::infinity()},2))
        throw std::runtime_error("missing ticks or invalid split validation");
    std::cout << "Matched " << checks << " JS fields across " << ticks << " simulation ticks (tolerance " << Tolerance << ").\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
