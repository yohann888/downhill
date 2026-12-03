#include "DownhillSim.h"
#include "SimMath.h"

namespace DownhillSim {
double Random::next() {
    value += 0x6d2b79f5u;
    auto n = (value ^ (value >> 15)) * (value | 1u);
    n ^= n + (n ^ (n >> 7)) * (n | 61u);
    return (n ^ (n >> 14)) / 4294967296.0;
}

ValueNoise::ValueNoise(std::uint32_t seed) {
    Random random(seed);
    for (int i = 0; i < 256; ++i) permutation[i] = i;
    for (int i = 255; i > 0; --i) {
        const auto j = static_cast<int>(random.next() * (i + 1));
        std::swap(permutation[i], permutation[j]);
    }
}

double ValueNoise::at(double x, double z) const {
    const double x0 = std::floor(x), z0 = std::floor(z);
    const double tx = smoothstep(0, 1, x - x0), tz = smoothstep(0, 1, z - z0);
    const auto wrap = [](double v) { return static_cast<unsigned>(std::fmod(v, 256) + 256) % 256; };
    const auto lattice = [&](double a, double b) {
        return permutation[(permutation[wrap(a)] + wrap(b)) % 256] / 127.5 - 1;
    };
    const double top = lattice(x0, z0) * (1 - tx) + lattice(x0 + 1, z0) * tx;
    const double bottom = lattice(x0, z0 + 1) * (1 - tx) + lattice(x0 + 1, z0 + 1) * tx;
    return top * (1 - tz) + bottom * tz;
}

namespace {
constexpr double S = 0.75;
double baseGrade(double s) {
    if (s < 40 * S) return 0.1;
    double grade = 0.21 + 0.035 * std::sin(s / 145) + 0.025 * std::sin(s / 57 + 1.1) + 0.012 * std::sin(s / 23 + 2.4);
    const double restOne = smoothstep(300*S, 320*S, s) * (1 - smoothstep(385*S, 405*S, s));
    const double restTwo = smoothstep(760*S, 780*S, s) * (1 - smoothstep(845*S, 865*S, s));
    grade += (0.06 - grade) * std::max(restOne, restTwo);
    double landing = 0;
    for (const double k : Terrain::Kickers)
        landing = std::max(landing, smoothstep(k-1, k+1, s) * (1-smoothstep(k+9, k+11, s)));
    return grade + (0.3 - grade) * landing;
}

double crossProfile(double d, double hw) {
    const double u = std::max(0.0, std::abs(d) - hw);
    const double cap = std::min(u, d < 0 ? 5.0 : 2.0);
    return 0.12 * (cap * cap) + (d < 0 ? 0.45 * std::max(0.0, u-5) : -0.3 * std::max(0.0, u-2));
}
}

Terrain::Terrain(std::uint32_t seed) : trail(seed), mountain(seed ^ 0x9e3779b9u) {
    int pathIndex = 0;
    for (double s = 60; s <= CourseLength - 60; s += 90) {
        const double side = pathIndex++ % 2 == 0 ? 1 : -1;
        if (std::none_of(Kickers.begin(), Kickers.end(), [s](double k){ return k >= s+30 && k <= s+50; }))
            returnPaths.push_back({s, side});
    }
    for (std::size_t i = 1; i < profile.size(); ++i)
        profile[i] = profile[i-1] - baseGrade(static_cast<double>(i) - 0.5);
    for (std::size_t i = 0; i < checkpoints_.size(); ++i) {
        const double z = -150.0 * static_cast<double>(i + 1);
        checkpoints_[i] = {centerX(z), z, headingAt(z)};
    }
}

double Terrain::centerX(double z) {
    return 18 * std::sin(z / 90) + 9 * std::sin(z / 37 + 1.3) + 4 * std::sin(z / 17 + 0.4);
}
double Terrain::headingAt(double z) { return std::atan2(centerX(z-0.5)-centerX(z+0.5), 1.0); }

double Terrain::halfWidth(double z) {
    const double s = -z;
    const double a = smoothstep(445*S,465*S,s) * (1-smoothstep(500*S,520*S,s));
    const double b = smoothstep(900*S,920*S,s) * (1-smoothstep(965*S,985*S,s));
    return 3 - 0.8 * std::max(a,b);
}

double Terrain::profileAt(double s) const {
    if (s < 0) return -0.1 * s;
    if (s > CourseLength) return profile.back() - (s-CourseLength) * baseGrade(CourseLength);
    const auto lower = static_cast<std::size_t>(s);
    if (lower == profile.size()-1) return profile.back();
    return profile[lower] + (profile[lower+1]-profile[lower]) * (s-static_cast<double>(lower));
}

Terrain::PathSample Terrain::pathAt(double x, double z) const {
    const double s = -z, hw = halfWidth(z), d = x-centerX(z), u = std::abs(d)-hw;
    PathSample best;
    if (u <= 0) return best;
    for (const auto& path : returnPaths) {
        const double start = path.s;
        if (s < start-10 || s > start+45 || sign(d) != path.side) continue;
        const double offset = 16 * (1-smoothstep(start,start+45,s));
        const double weight = smoothstep(start-10,start,s) * (1-smoothstep(1.1,1.1+1.5,std::abs(u-offset)));
        if (weight > best.weight)
            best = {weight, profileAt(s) + crossProfile(path.side * (hw+offset),hw)};
    }
    return best;
}
double Terrain::pathWeightAt(double x, double z) const { return pathAt(x,z).weight; }

double Terrain::heightAt(double x, double z) const {
    const double s = -z, d = x-centerX(z), hw = halfWidth(z);
    double height = profileAt(s), lift = 0;
    for (const double k : Kickers)
        if (s >= k-6 && s < k) lift += 1.2 * smoothstep(k-6,k,s);
    if (std::abs(d) <= hw) {
        height += lift;
        height += trail.at(x/3,z/3) * 0.08;
    } else {
        const double rough = height + crossProfile(d,hw) + mountain.at(x/18,z/18) * std::min(8.0,(std::abs(d)-hw)*0.14);
        const auto path = pathAt(x,z);
        height = path.weight > 0 ? rough + (path.bench-rough)*path.weight : rough;
        height += lift * (1-smoothstep(hw,hw+2.5,std::abs(d)));
    }
    return height;
}

Surface Terrain::surfaceAt(double x, double z) const {
    const double d = std::abs(x-centerX(z)), hw = halfWidth(z);
    const double t = pathWeightAt(x,z) >= 0.5 ? 0 : smoothstep(Shoulder,Shoulder+ShoulderBlend,std::max(0.0,d-hw));
    return {CrrTrail+(CrrOff-CrrTrail)*t, MuTrail+(MuOff-MuTrail)*t,
            d > hw+OutOfBounds || z < FinishZ-30 || z > 20};
}
}
