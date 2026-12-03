#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace DownhillSim {
inline constexpr double DT = 1.0 / 120;
inline constexpr double G = 9.81;
inline constexpr double Pi = 3.14159265358979323846;
inline constexpr double CourseLength = 900;
inline constexpr double FinishZ = -CourseLength;
inline constexpr double StartZ = -6;
inline constexpr double PickupRadius = 1.3;
inline constexpr double PickupReach = 3;

class Random {
public:
    explicit Random(std::uint32_t seed) : value(seed) {}
    double next();
private:
    std::uint32_t value;
};

class ValueNoise {
public:
    explicit ValueNoise(std::uint32_t seed);
    double at(double x, double z) const;
private:
    std::array<int, 256> permutation{};
};

struct Surface { double crr, mu; bool outOfBounds; };
struct Checkpoint { double x, z, heading; };
struct ReturnPath { double s, side; };

class Terrain {
public:
    explicit Terrain(std::uint32_t seed = 1);
    double heightAt(double x, double z) const;
    Surface surfaceAt(double x, double z) const;
    static double centerX(double z);
    static double halfWidth(double z);
    static double headingAt(double z);
    double pathWeightAt(double x, double z) const;
    double totalDrop() const { return -profile.back(); }
    const std::vector<ReturnPath>& paths() const { return returnPaths; }
    const std::array<Checkpoint, 6>& checkpoints() const { return checkpoints_; }
    inline static constexpr std::array<double, 5> Kickers{135,292.5,457.5,626.25,787.5};
private:
    struct PathSample { double weight = 0, bench = 0; };
    double profileAt(double s) const;
    PathSample pathAt(double x, double z) const;
    ValueNoise trail, mountain;
    std::array<double, 901> profile{};
    std::vector<ReturnPath> returnPaths;
    std::array<Checkpoint, 6> checkpoints_{};
};

enum class ObstacleType { Tree, Rock, Stump, Log };
struct Walk { double amp, speed, phase; };
struct Obstacle {
    ObstacleType type;
    double x = 0, z = 0, r = 0, h = 0, rot = 0;
    double x1 = 0, z1 = 0, x2 = 0, z2 = 0;
    double hx = 0, hz = 0, foliageRadius = 0, treeScale = 0;
    int treeVariant = 0, dir = 1;
    double baseX = 0;
    std::optional<Walk> walk{};
};
std::vector<Obstacle> createObstacles(const Terrain& terrain, std::uint32_t seed = 7);
void updateMovingObstacles(std::vector<Obstacle>& obstacles, double time);
double obstacleClearance(const Obstacle& obstacle, double x, double z);

enum class PickupType { Energy, Coffee };
struct Pickup { PickupType type; double x, z, s; bool taken = false; };
std::vector<Pickup> createPickups(const Terrain& terrain, const std::vector<Obstacle>& obstacles);

struct Input { double throttle = 0, brake = 0, steer = 0; bool jump = false; };
enum class Crash { None, Washout, OffCourse, Tree, Rock, Stump, Log };
struct Point { double x, z; };
struct Bike {
    double x = 0, y = 0, z = 0, heading = 0, v = 0, vy = 0;
    bool airborne = false, heavyLanding = false, slipping = false;
    double landingImpact = 0, steer = 0, brake = 0, lean = 0, slipTimer = 0;
    Crash crashed = Crash::None;
    double aLat = 0, aLatSigned = 0, aLong = 0, load = 1, skid = 0;
    std::optional<double> gripLimit;
    double jumpCooldown = 0, boostTime = 0, boostTarget = 0, doubleJumpTime = 0;
    bool doubleJumpUsed = false, doubleJumped = false, jumpHeld = false;
    double jumpBuffer = 0, groundedTimer = 0, lastGroundY = 0;
    std::optional<Point> foliageHit;
    std::vector<std::size_t> foliageTrees;
};
Bike createBike(const Terrain& terrain, double x, double z, double heading = 0);
void applyPickup(Bike& bike, PickupType type);
void stepBike(Bike& bike, const Input& input, const Terrain& terrain,
              const std::vector<Obstacle>& obstacles, double dt = DT);

using GhostFrame = std::array<double, 5>;
struct Ghost { double dt; std::vector<GhostFrame> frames; };

class GhostRecorder {
public:
    explicit GhostRecorder(double interval = 0.1);
    void reset();
    void sample(double time, const Bike& bike);
    const Ghost& ghost() const { return data; }
private:
    Ghost data;
    std::optional<double> previousTime;
    GhostFrame previousFrame{};
    double nextSampleTime = 0;
};

std::optional<GhostFrame> sampleGhost(const Ghost& ghost, double time);
std::optional<double> ghostTimeAtZ(const Ghost& ghost, double checkpointZ);
std::optional<double> splitDelta(double runTime, double bestTime);
bool validSplits(const std::vector<double>& times, std::size_t checkpointCount);
}
