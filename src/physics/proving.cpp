// The proving ground. When a race has run a while, it copies each car to memory of its own, sets the copy up again with
// what a test asks for, puts it on flat tarmac without end, drives it and writes down what it did. It is the game's own
// physics (this directory's), step by step as in a race, but for the ground and the driver. The race waits meanwhile and
// isn't changed.
//
//   FM2_PROVING=<tests>  FM2_PROVING_OUT=<results>      (tools/decomp/deck/proving.py writes the one and reads the other)
//
//   FM2_PROVING_FOLLOW=1   then waits for <tests>.1, answers in <results>.1, and so on until a file says "end" (a search
//                          that chooses its next tests by the last answers: tools/decomp/deck/tune_search.py)
//   FM2_TUNE="<kg> <front weight> t<n>=<v> ..."   no test: the race's cars of that stock weight and balance get these sliders
//   FM2_LAPLOG=<file>      no test: where each car is, how fast and how hard it corners, 20 times a second
//   FM2_ALONE=1            no test: once the race is on, every car but the first hangs high above the track, out of its way
//
// A line of tests: a name, a kind of test and settings, with spaces between
//   t<n>=<v>        the tuning slider Tuning::all[n], 0 to 1
//   d<hex>=<v>      a number of CarData's; d<hex>*=<v> times what the car has, d<hex>+=<v> plus it
//   u<hex>=<v>      a whole number of CarData's (the assists: 26B0 ABS, 26B4 traction, 26B8 stability; 26C0 wear and heat)
//   F<x>            the final drive times x
//   WF<mm> WR<mm> RF<in> RR<in>   wider tyres and bigger rims, front and rear
//   only=<n>        only on the race's car n
//   speed= to= pedal= time= warm= stick= runs=      the test's own: mph, mph, 0 to 1, s, F the tyres begin at, -1 to 1, how often
// Kinds: brake (from speed to a stop at that pedal, or with a stick to see if it still turns), launch (from a standstill at full throttle), corner (at a held speed,
// the stick slowly over to the end), grip (as corner, but what it can keep up), turn (the stick over at once, at a held speed), exit (full throttle out of
// a corner with the stick held), pi (its performance index), show (the car itself)
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "physics/events.h"
#include "physics/forces.h"
#include "physics/performance.h"
#include "physics/proving.h"
#include "physics/rotation.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_8237C478); // the game's memory allocator
PPC_FUNC(sub_825B7080); // a car's performance index
void Log(const char* format, ...);

namespace physics::proving
{
constexpr uint32_t kCarSize = 0x3A40, kDataSize = 0x2700, kTyreSize = 0xC00;
constexpr float kFrame = 1.0f / 60.0f;

static const char* Tests()
{
    static const char* const file = std::getenv("FM2_PROVING");
    return file;
}

static std::mutex s_lock;
static std::map<uint32_t, std::vector<uint8_t>> s_data; // by the car's address
// FM2_TUNE: sliders for the race itself
static void Tune(CarData data)
{
    static const char* const wanted = std::getenv("FM2_TUNE");
    if (!wanted || t_testing)
        return;
    std::istringstream words(wanted);
    float kilos = 0.0f, frontWeight = 0.0f;
    words >> kilos >> frontWeight;
    if (std::fabs(kilos - data.massStock) > 0.1f || std::fabs(frontWeight - data.frontWeight) > 1e-4f)
        return;
    for (std::string word; words >> word;)
        if (const size_t equals = word.find('='); word[0] == 't' && equals != std::string::npos)
            if (const uint32_t which = uint32_t(std::atoi(word.c_str() + 1)); which < Tuning::kCount)
                data.tuning.all[which] = std::strtof(word.c_str() + equals + 1, nullptr);
    static int said = 0;
    if (said++ < 4)
        Log("proving: FM2_TUNE set on a car of %.0f kg", data.massStock);
}
static void LapLog(World world)
{
    static const char* const file = std::getenv("FM2_LAPLOG");
    static std::FILE* const out = file ? std::fopen(file, "w") : nullptr;
    static uint32_t frame = 0;
    static double clock = 0.0;
    const World::List cars = world.cars();
    if (!out || cars.count < 2)
        return;
    clock += kFrame;
    if (frame++ % 3 != 0)
        return;
    for (uint32_t i = 0; i < cars.count; i++)
    {
        const Car car{ { world.base, cars[i] } };
        const Vector v = car.velocity, spin = car.angularVelocity, at = car.position;
        std::fprintf(out, "%.3f\t%u\t%.2f\t%.2f\t%.2f\t%.3f\t%.4f\t%u\t%.4f\t%.3f\t%.0f\t%.0f\t%.4f\t%.4f\t%.4f\t%.4f\n", clock, i, at[0], at[1], at[2], Length(v), spin[1], car.wheelsTouching(), car.frontWeight,
            Dot(v, car.right), car.wheel(0).treadMiddle, car.wheel(0).pressure, car.wheel(0).bumpStopDepth, car.wheel(1).bumpStopDepth, car.wheel(2).bumpStopDepth, car.wheel(3).bumpStopDepth);
    }
}
static void KeepOthersAway(World world)
{
    static const bool wanted = std::getenv("FM2_ALONE") != nullptr;
    static std::map<uint32_t, Vector> places;
    const World::List cars = world.cars();
    if (!wanted || cars.count < 2)
        return;
    const Car first{ { world.base, cars[0] } };
    if (places.empty() && (first.clutchTime < 0.0f || Length(first.velocity) < 5.0f)) // (not on the grid)
        return;
    for (uint32_t i = 1; i < cars.count; i++)
    {
        const Car car{ { world.base, cars[i] } };
        if (!places.count(i))
        {
            const Vector at = car.position;
            places[i] = Point(at[0] + 40.0f * i, at[1] + 500.0f, at[2]);
        }
        car.position = places[i];
        car.velocity = Point(0.0f, 0.0f, 0.0f);
    }
}
void Note(Car car, CarData data)
{
    Tune(data);
    if (!Tests() || t_testing)
        return;
    const std::lock_guard hold(s_lock);
    s_data[car.at].assign(data.base + data.at, data.base + data.at + kDataSize);
}

struct Test
{
    std::string name, kind;
    std::vector<std::string> settings;
    float speed = 100.0f, to = 0.0f, pedal = 1.0f, time = 20.0f, warm = 0.0f, stick = 0.0f, runs = 1.0f, only = -1.0f;
};

// The memory the copies are in, and flat ground
struct Ground
{
    uint8_t* base;
    uint32_t car, data, tyres, triangle, list;

    explicit Ground(uint8_t* base, uint8_t surface) : base(base)
    {
        CallGame(sub_8237C478, base, 0xC000);
        uint32_t at = (t_context->r3.u32 + 127) & ~127u;
        const auto take = [&](uint32_t size) { const uint32_t was = at; at += (size + 127) & ~127u; return was; };
        car = take(kCarSize), data = take(kDataSize), tyres = take(kTyreSize * 4), triangle = take(0x80), list = take(16);
        std::memset(base + triangle, 0, 0x80);
        const Contact flat{ { base, triangle } };
        flat.surface = surface;
        flat.normal = Point(0.0f, 1.0f, 0.0f);
        constexpr float kFar = 200000.0f; // m
        const float x[] = { 0.0f, kFar, -kFar }, z[] = { kFar, -kFar, -kFar };
        for (uint32_t i = 0; i < 3; i++)
        {
            const Corner corner{ { base, triangle + 0x20 + i * 0x20 } };
            corner.position = Point(x[i], 0.0f, z[i]);
            corner.normalBits = 511u << 22; // up
            lift::Store<uint32_t>(base, triangle + 4 + i * 4, corner.at);
        }
        lift::Store<uint32_t>(base, list, triangle);
    }
};

struct Driven // a copy of a car, and what it does
{
    const Ground& ground;
    Car car;
    CarData data;
    float clock = 0.0f, wrong = 0.0f;
    uint32_t off = 0, wheelFrames = 0; // wheels in the air

    Driven(const Ground& ground, Car real, const std::vector<uint8_t>& from, const Test& test)
        : ground(ground), car{ { ground.base, ground.car } }, data{ { ground.base, ground.data } }
    {
        uint8_t* base = ground.base;
        std::memcpy(base + ground.car, base + real.at, kCarSize);
        std::memcpy(base + ground.data, from.data(), kDataSize);
        for (uint32_t at = ground.car; at < ground.car + kCarSize; at += 4) // what points into the car itself
        {
            const uint32_t to = lift::Load<uint32_t>(base, at);
            if (to >= real.at && to < real.at + kCarSize)
                lift::Store<uint32_t>(base, at, to - real.at + ground.car);
        }
        for (uint32_t i = 0; i < 4; i++)
        {
            const uint32_t own = ground.tyres + i * kTyreSize;
            std::memcpy(base + own, base + real.wheel(i).tyre.at, kTyreSize);
            lift::Store<uint32_t>(base, car.wheel(i).at + 0x3B0, own);
        }
        data.automatic = 1;
        data.damage = 0;
        data.tyreWear = 0;
        for (const std::string& s : test.settings)
            Apply(s);
        car.isAI = 0, car.feelsWheel = 0, car.light = 0, car.simulated = 0, car.elsewhere = 0, car.noWheelspin = 0;
        RefitCar(car, data);
        MakeAsNew(car);
        const Wheel front = car.wheel(0), rear = car.wheel(2);
        const float ahead = front.radius - front.hubHeight, behind = rear.radius - rear.hubHeight;
        car.position = Point(0.0f, MulAdd(ahead - behind, car.frontWeight, behind), 0.0f);
        for (uint32_t i = 0; test.warm > 0.0f && i < 4; i++)
        {
            const Wheel wheel = car.wheel(i);
            wheel.treadLeft = wheel.treadMiddle = wheel.treadRight = test.warm;
        }
        FindIt();
    }
    void Apply(const std::string& s)
    {
        if (s[0] == 'W' || s[0] == 'R') // a wider tyre (mm) or a bigger rim (inches), as high as before
        {
            const TyreSource tyre = s[1] == 'F' ? data.frontTyre : data.rearTyre;
            const float more = std::strtof(s.c_str() + 2, nullptr);
            float side = tyre.width * tyre.aspect; // mm times %
            if (s[0] == 'W')
                tyre.width = tyre.width + more;
            else
                side -= more * 12.7f * 100.0f, tyre.rim = tyre.rim + more;
            tyre.aspect = side / tyre.width;
            return;
        }
        if (s[0] == 'F') // F<x>: the final drive times x
        {
            const Settings limits(ground.base);
            const float least = limits.TuneFinalDriveRatioMin, most = limits.TuneFinalDriveRatioMax, share = data.tuning.finalDrive;
            const float ratio = share < 0.0f ? data.finalDrive : Between(least, most, share);
            data.tuning.finalDrive = (ratio * std::strtof(s.c_str() + 1, nullptr) - least) / (most - least);
            return;
        }
        const uint32_t which = uint32_t(std::strtoul(s.c_str() + 1, nullptr, s[0] == 't' ? 10 : 16));
        const size_t equals = s.find('=');
        const char how = s[equals - 1];
        const float v = std::strtof(s.c_str() + equals + 1, nullptr);
        if (s[0] == 't')
            data.tuning.all[which] = v;
        else if (s[0] == 'u')
            lift::Store<uint32_t>(ground.base, data.at + which, uint32_t(v));
        else
        {
            const float was = lift::Load<float>(ground.base, data.at + which);
            lift::Store<float>(ground.base, data.at + which, how == '*' ? was * v : how == '+' ? was + v : v);
        }
    }
    void FindIt()
    {
        for (uint32_t i = 0; i < 4; i++)
            FindGround(car, ground.list, 1, i, false);
        for (uint32_t i = 0; i < 4; i++)
            geometry::Place(car, i);
    }
    float speed() const { return Dot(car.velocity, car.forward); }
    void Frame(float throttle, float brake, float stick)
    {
        const auto pedal = [](float v) { return uint8_t(std::min(std::max(v, 0.0f), 1.0f) * 255.0f + 0.5f); };
        car.throttle = pedal(throttle);
        car.brakePedal = pedal(brake);
        car.steering = int8_t(std::min(std::max(stick, -1.0f), 1.0f) * 127.0f);
        car.buttons = 0;
        car.askedPedals = car.pedals;
        car.askedSteer = car.steerWord;
        StepCar(car, kFrame);
        for (uint32_t i = 0; i < 4; i++) // (as walls.cpp's car_meets_triangles)
        {
            const Wheel wheel = car.wheel(i);
            if (wheel.touching)
                wheel.spring = AtLeast(SubMul(wheel.spring, wheel.springSpeed, kFrame), wheel.travelTop);
        }
        FindIt();
        for (uint32_t i = 0; i < 4; i++, wheelFrames++)
            off += car.wheel(i).touching == 0;
        clock += kFrame;
    }
    // Keeps a speed by the throttle
    void Hold(float target, float stick)
    {
        const float off = target - speed();
        wrong = std::min(std::max(wrong + off * kFrame, -2.0f), 4.0f);
        Frame(off * 0.5f + wrong * 0.5f, 0.0f, stick);
    }
    // Rolling at a speed, in the gear the game picks for it
    void Roll(float target)
    {
        for (int i = 0; i < 30; i++)
            Frame(0.0f, 1.0f, 0.0f);
        car.velocity = Point(0.0f, 0.0f, target);
        for (uint32_t i = 0; i < 4; i++)
            car.wheel(i).spin = target / car.wheel(i).radius;
        const uint32_t gears = car.gears;
        uint32_t gear = 1;
        const auto engineAt = [&](uint32_t g) { return target / car.wheel(car.driven == Drive::FrontWheels ? 0 : 2).radius * car.gearRatio(int32_t(g)) * Final(); };
        while (gear + 1 < gears && engineAt(gear) > car.engine.redline * 0.8f)
            gear++;
        car.gear = int32_t(gear), car.gearWanted = int32_t(gear), car.shiftRatio = car.gearRatio(int32_t(gear));
        car.gearboxOut = target / car.wheel(2).radius * Final();
        car.engine.speed = std::min(engineAt(gear), car.engine.redline);
        car.clutchMode = ClutchMode::Driving, car.clutchPedal = 0.0f, car.declutched = 0;
        wrong = 0.4f;
        for (int i = 0; i < 180; i++)
            Hold(target, 0.0f);
        clock = 0.0f;
    }
    float Final() const { return car.driven == Drive::AllWheels ? car.rearDifferential.ratio : car.axleRatio; }
};

static std::string Text(const char* format, auto... values)
{
    char text[1024];
    std::snprintf(text, sizeof text, format, values...);
    return text;
}

// ---- the tests ------------------------------------------------------------------------------------------------------
static std::string Brake(Driven& d, const Test& test)
{
    const float from = test.speed * kMph, to = test.to * kMph;
    d.Roll(from + 0.5f);
    float metres = 0.0f, seconds = 0.0f, last = d.speed(), mostTurned = 0.0f, locked[2] = {}, frames = 0.0f;
    float side = 0.0f;
    bool counting = false;
    while (d.clock < 60.0f)
    {
        d.Frame(0.0f, test.pedal, test.stick);
        const float now = test.stick != 0.0f ? Length(d.car.velocity) : d.speed();
        if (!counting && now <= from)
            counting = true, last = from, side = d.car.position[0];
        if (counting)
        {
            const float part = now > to ? 1.0f : (last - to) / std::max(last - now, 1e-6f); // of this frame, until it was that slow
            metres += (last + std::max(now, to)) * 0.5f * kFrame * part, seconds += kFrame * part, frames += 1.0f;
            locked[0] += std::fabs(d.car.wheel(0).spin) * d.car.wheel(0).radius < now * 0.3f ? 1.0f : 0.0f;
            locked[1] += std::fabs(d.car.wheel(2).spin) * d.car.wheel(2).radius < now * 0.3f ? 1.0f : 0.0f;
        }
        mostTurned = std::max(mostTurned, std::fabs(std::atan2(d.car.forward[0], d.car.forward[2])));
        if (now <= std::max(to, 0.3f))
            break;
        last = now;
    }
    return Text("metres=%.3f seconds=%.3f gees=%.4f aside=%.2f frontlocked=%.2f rearlocked=%.2f turned=%.1f", metres, seconds,
        (from * from - to * to) / (2.0f * metres * kGravity), std::fabs(d.car.position[0] - side), locked[0] / frames, locked[1] / frames, mostTurned / kDegrees);
}
static std::string Launch(Driven& d, const Test& test)
{
    for (int i = 0; i < 30; i++)
        d.Frame(0.0f, 1.0f, 0.0f);
    d.clock = 0.0f;
    float at60 = 0, at100 = 0, at150 = 0, quarter = 0, trap = 0, kilometre = 0, metres = 0, most = 0, last = 0;
    while (d.clock < test.time)
    {
        d.Frame(test.pedal, 0.0f, 0.0f);
        const float now = d.speed();
        const auto passes = [&](float& mark, float speed) { if (mark == 0 && now >= speed) mark = d.clock - kFrame * (now - speed) / std::max(now - last, 1e-6f); };
        passes(at60, 60 * kMph), passes(at100, 100 * kMph), passes(at150, 150 * kMph);
        metres += (now + last) * 0.5f * kFrame;
        const auto reaches = [&](float& mark, float distance) { return mark == 0 && metres >= distance ? mark = d.clock - (metres - distance) / now, true : false; };
        if (reaches(quarter, 402.336f))
            trap = now / kMph;
        reaches(kilometre, 1000.0f);
        most = std::max(most, now), last = now;
    }
    return Text("to60=%.3f to100=%.3f to150=%.3f quarter=%.3f trap=%.2f km=%.3f top=%.2f gear=%d", at60, at100, at150, quarter, trap, kilometre, most / kMph, d.car.gear);
}
// The most it corners at: the best second's mean, while it keeps its speed within a few percent
static std::string Corner(Driven& d, const Test& test)
{
    const float target = test.speed * kMph;
    d.Roll(target);
    constexpr size_t kMean = 60;
    std::vector<float> gees;
    float best = 0, bestStick = 0, front = 0, rear = 0, lean = 0, height = 0, steer = 0;
    Vector was = d.car.velocity;
    while (d.clock < test.time)
    {
        const float stick = d.clock / test.time;
        d.Hold(target, stick);
        const Vector now = d.car.velocity, change = now - was;
        const float fast = Length(now);
        gees.push_back(std::fabs(now[2] * change[0] - now[0] * change[2]) / std::max(fast, 1.0f) / kFrame / kGravity);
        was = now;
        if (d.speed() < target * 0.93f || std::fabs(Dot(now, d.car.right)) > fast * 0.35f)
            break; // (it can't hold the speed, or it slides away)
        if (gees.size() < kMean)
            continue;
        float mean = 0;
        for (size_t i = gees.size() - kMean; i < gees.size(); i++)
            mean += gees[i] / float(kMean);
        if (mean > best)
        {
            best = mean, bestStick = stick, steer = d.car.steer / kDegrees;
            front = (d.car.wheel(0).slipMean + d.car.wheel(1).slipMean) * 0.5f, rear = (d.car.wheel(2).slipMean + d.car.wheel(3).slipMean) * 0.5f;
            lean = std::asin(std::min(std::max(d.car.right[1], -1.0f), 1.0f)) / kDegrees;
            height = d.car.position[1];
        }
    }
    const float slid = std::fabs(Dot(d.car.velocity, d.car.right)) / std::max(Length(d.car.velocity), 1.0f);
    return Text("gees=%.4f stick=%.3f steer=%.2f frontslip=%.3f rearslip=%.3f lean=%.2f height=%.3f lasted=%.2f sideways=%.2f speed=%.1f", best, bestStick, steer,
        front, rear, lean, height, d.clock, slid, d.speed() / kMph);
}
// The most it can keep up: the stick in steps, each held 2.5 s from tyres as warm as asked, and what the second half gave
static std::string Grip(Driven& d, const Test& test)
{
    const float target = test.speed * kMph;
    d.Roll(target);
    float best = 0, bestStick = 0, bestSlide = 0, front = 0, rear = 0, lean = 0, psiFront = 0, psiRear = 0, bestSpeed = 0;
    float loads[4] = {}, touches[4] = {}, stops[4] = {};
    bool lost = false;
    for (float stick = 0.2f; stick < 1.01f && !lost; stick += 0.05f)
    {
        for (uint32_t i = 0; test.warm > 0.0f && i < 4; i++)
        {
            const Wheel wheel = d.car.wheel(i);
            wheel.treadLeft = wheel.treadMiddle = wheel.treadRight = test.warm;
        }
        float mean = 0, slide = 0, fast = 0;
        constexpr int kFrames = 150;
        for (int i = 0; i < kFrames && !lost; i++)
        {
            const Vector was = d.car.velocity;
            d.Hold(target, stick);
            const Vector now = d.car.velocity, change = now - was;
            const float speed = Length(now);
            lost = d.speed() < target * 0.93f || std::fabs(Dot(now, d.car.right)) > speed * 0.35f;
            if (i < kFrames / 2)
                continue;
            mean += std::fabs(now[2] * change[0] - now[0] * change[2]) / std::max(speed, 1.0f) / kFrame / kGravity / float(kFrames / 2);
            slide = std::max(slide, std::fabs(std::atan2(Dot(now, d.car.right), d.speed())) / kDegrees);
            fast = speed / kMph;
        }
        if (lost || mean <= best)
            continue;
        best = mean, bestStick = stick, bestSlide = slide, bestSpeed = fast;
        front = (d.car.wheel(0).slipMean + d.car.wheel(1).slipMean) * 0.5f, rear = (d.car.wheel(2).slipMean + d.car.wheel(3).slipMean) * 0.5f;
        lean = std::asin(std::min(std::max(d.car.right[1], -1.0f), 1.0f)) / kDegrees;
        psiFront = d.car.wheel(0).pressure, psiRear = d.car.wheel(2).pressure;
        for (uint32_t i = 0; i < 4; i++)
            loads[i] = d.car.wheel(i).suspensionLoad, stops[i] = d.car.wheel(i).bumpStopDepth, touches[i] = d.car.wheel(i).touching ? 1.0f : 0.0f;
    }
    return Text("gees=%.4f stick=%.2f slid=%.2f frontslip=%.3f rearslip=%.3f lean=%.2f psif=%.2f psir=%.2f load0=%.3f load1=%.3f load2=%.3f load3=%.3f stop0=%.4f stop1=%.4f stop2=%.4f stop3=%.4f down=%.0f lost=%d speed=%.1f", best, bestStick,
        bestSlide, front, rear, lean, psiFront, psiRear, loads[0], loads[1], loads[2], loads[3], stops[0], stops[1], stops[2], stops[3], touches[0] + touches[1] + touches[2] + touches[3], int(lost), bestSpeed);
}
// How fast it answers: the stick over at once
static std::string Turn(Driven& d, const Test& test)
{
    const float target = test.speed * kMph;
    d.Roll(target);
    std::vector<float> yaw;
    float leaned = 0, slid = 0;
    for (float t = 0; t < test.time; t += kFrame)
    {
        d.Hold(target, test.pedal);
        yaw.push_back(std::fabs(d.car.angularVelocity[1]));
        slid = std::max(slid, std::fabs(std::atan2(Dot(d.car.velocity, d.car.right), d.speed())));
        leaned = std::max(leaned, std::fabs(std::asin(std::min(std::max(d.car.right[1], -1.0f), 1.0f))));
    }
    float steady = 0, most = 0;
    const size_t tail = yaw.size() / 4;
    for (size_t i = yaw.size() - tail; i < yaw.size(); i++)
        steady += yaw[i] / float(tail);
    float answers = 0;
    for (size_t i = 0; i < yaw.size(); i++)
    {
        most = std::max(most, yaw[i]);
        if (answers == 0 && yaw[i] >= steady * 0.9f)
            answers = float(i + 1) * kFrame;
    }
    return Text("yaw=%.3f answers=%.3f overshoot=%.3f lean=%.2f speed=%.1f slid=%.2f", steady / kDegrees, answers, most / std::max(steady, 1e-3f), leaned / kDegrees, d.speed() / kMph,
        slid / kDegrees);
}
// Out of a corner: a held speed and stick, then full throttle with the same stick
static std::string Exit(Driven& d, const Test& test)
{
    d.Roll(test.speed * kMph);
    while (d.clock < 3.0f)
        d.Hold(test.speed * kMph, test.stick);
    const float before = Length(d.car.velocity), yaw = std::fabs(d.car.angularVelocity[1]);
    float turned = 0, slid = 0, inside = 0;
    for (float t = 0; t < test.time; t += kFrame)
    {
        d.Frame(test.pedal, 0.0f, test.stick);
        turned += std::fabs(d.car.angularVelocity[1]) * kFrame;
        slid = std::max(slid, std::fabs(std::atan2(Dot(d.car.velocity, d.car.right), d.speed())));
        inside = std::max(inside, std::fabs(d.car.driveWheel(0).slipForwardMean - d.car.driveWheel(1).slipForwardMean));
    }
    return Text("gained=%.3f turned=%.2f held=%.3f slid=%.2f spins=%.2f yaw=%.2f", (Length(d.car.velocity) - before) / kMph, turned / kDegrees, turned / std::max(yaw * test.time, 1e-3f),
        slid / kDegrees, inside, yaw / kDegrees);
}
// A braking test's first frames, one by one
static std::string Trace(Driven& d, const Test& test)
{
    std::string s = Text("limits=%.3f/%.3f/%.3f/%.3f reapply=%.4f strength=%.3f/%.3f", d.car.absSlipFront, d.car.absSlipFrontTurned, d.car.absSlipRear, d.car.absSlipRearTurned,
        d.car.absReapply, d.car.wheel(0).brakeStrength, d.car.wheel(2).brakeStrength);
    d.Roll(test.speed * kMph);
    for (int i = 0; i < 60; i++)
    {
        d.Frame(0.0f, test.pedal, test.stick);
        const Wheel f = d.car.wheel(0), r = d.car.wheel(2);
        s += Text(" %d:v%.2f,f(b%.2f,slip%.2f/%.2f,since%.3f,t%u,load%.1f)r(b%.2f,slip%.2f,since%.3f,t%u)", i, d.speed(), f.brake, f.slipForwardMean, f.slipForwardShare, f.sinceRelease, f.touching, f.suspensionLoad, r.brake,
            r.slipForwardMean, r.sinceRelease, r.touching);
    }
    return s;
}
static std::string Show(Driven& d, const Test&)
{
    const Car c = d.car;
    const CarData data = d.data;
    std::string s = Text("mass=%.1f frontweight=%.4f driven=%u gears=%u abs=%d wing=%d/%d charger=%d turbo=%d redline=%.0f grip=%.3f/%.3f", c.mass * 100.0f, c.frontWeight, c.driven, c.gears,
        c.absFitted, data.frontAero.fitted, data.rearAero.fitted, c.charger, c.turbo, c.engine.redline / kRpm, c.wheel(0).baseGrip, c.wheel(2).baseGrip);
    for (const float mph : { 40.0f, 80.0f, 120.0f })
        s += Text(" brakes%.0f=%.4f corners%.0f=%.4f pulls%.0f=%.4f", mph, MostBraking(c, mph * kMph) / kGravity, mph, MostCornering(c, mph * kMph) / kGravity, mph,
            MostAcceleration(c, mph * kMph) / kGravity);
    for (uint32_t i = 0; i < Tuning::kCount; i++)
        s += Text(" t%u=%.4f", i, data.tuning.all[i]);
    s += Text(" widths=%.0f/%.0f rims=%.0f/%.0f ground=%u", data.frontTyre.width, data.rearTyre.width, data.frontTyre.rim, data.rearTyre.rim, uint32_t(Contact{ { c.base, d.ground.triangle } }.surface));
    s += Text(" wheelbase=%.4f tracks=%.4f/%.4f spheres=%u spheresgrow=%.3f spheresscale=%.3f", data.wheelbase, data.frontTrack, data.rearTrack, data.spheres, data.spheresGrow, data.spheresScale);
    return s;
}

// ---- the performance index ------------------------------------------------------------------------------------------
// How the game rates a car (its 825B7080 -> 825B6D40): eighteen numbers about it go into a small neural network, whose
// weights come with the game (Media/AI/PerfPrediction/carperfpred.nn; the ranges in carperfpredcnst.bin)
struct Network : Object
{
    FIELD(int32_t, hidden, 0x8);
    FIELD(double, response, 0x18);
    double weight(uint32_t i) const { return lift::Load<double>(base, lift::Load<uint32_t>(base, at + 0x24) + i * 8); }
    int32_t neurons(uint32_t layer) const { return lift::Load<int32_t>(base, lift::Load<uint32_t>(base, at + 0x44) + layer * 4); }
    int32_t inputs(uint32_t layer) const { return lift::Load<int32_t>(base, lift::Load<uint32_t>(base, at + 0x54) + layer * 4); }

    double operator()(std::vector<double> values) const
    {
        uint32_t w = 0;
        for (int32_t layer = 0; layer <= hidden; layer++)
        {
            std::vector<double> next;
            for (int32_t n = 0; n < neurons(uint32_t(layer)); n++)
            {
                double sum = 0.0;
                for (int32_t i = 0; i < inputs(uint32_t(layer)); i++)
                    sum += weight(w++) * values[size_t(i)];
                sum -= weight(w++); // its threshold
                next.push_back(1.0 / (std::exp(-(sum / response)) + 1.0));
            }
            values = next;
        }
        return values[0];
    }
};
struct Rater : Object // the network, and the least and the most of what goes in
{
    POINTER(Network, network, 0x0);
    double share(double v, uint32_t of) const
    {
        const double range = lift::Load<double>(base, at + of), least = lift::Load<double>(base, at + of + 8);
        return std::min(std::max((v - least) / range, 0.0), 1.0);
    }
    enum : uint32_t { Brakes = 0x8, Pulls = 0x18, Corners = 0x28, Turns = 0x58 };
};
static float SlipAtPeak(Wheel wheel, float load)
{
    const uint32_t table = wheel.tyre.at + TyreData::kSideTable;
    const auto number = [&](uint32_t at) { return lift::Load<float>(wheel.base, table + at); };
    return Ramp(load, number(0x0), number(0x30), number(0x4), number(0x1C8));
}
static std::vector<double> Measures(Car car, Rater rater)
{
    constexpr float kStep = 11.176f; // m/s: 25 mph
    std::vector<double> in;
    for (int i = 1; i < 4; i++) // 50, 100 and 150 mph
    {
        const float speed = float(i) * kStep * 2.0f;
        float front, rear;
        in.push_back(rater.share(MostBraking(car, speed), Rater::Brakes));
        const double corners = rater.share(MostCornering(car, speed, &front, &rear), Rater::Corners);
        in.push_back((SlipAtPeak(car.wheel(2), rear) + SlipAtPeak(car.wheel(1), front)) * 0.5f); // rad, and not brought to 0-1 as the others are
        in.push_back(corners);
    }
    for (int i = 1; i < 8; i++) // 25 to 175 mph
        in.push_back(rater.share(MostAcceleration(car, float(i) * kStep), Rater::Pulls));
    in.push_back(rater.share(lift::Load<float>(car.base, car.at + Car::kInverseInertia + 0x14), Rater::Turns));
    in.push_back(double(int32_t(car.driven)) * 0.5);
    return in;
}
// A car mustn't gain by worse parts, and the network may think so: so the game also tries less torque and less brake grip, and
// takes the best it finds
static double Index(Car car, Rater rater, float stockBrakes)
{
    const float torque = car.gearEfficiency, brakes = car.brakeGripScale;
    const uint8_t shifting = car.shifting;
    car.shifting = 1;
    double best = 0.0;
    for (const float less : { 1.0f, 0.95f, 0.9f, 0.85f, 0.8f, 0.75f, 0.7f, 0.65f })
        for (float grip = brakes;;)
        {
            car.gearEfficiency = less * torque, car.brakeGripScale = grip;
            best = std::max(best, rater.network(Measures(car, rater)));
            if (!(stockBrakes < grip - 0.001f))
                break;
            const float below = grip - 0.001f;
            if (!(below > 1.0f))
                break;
            grip = below > 1.03f ? 1.03f : below > 1.01f ? 1.01f : 1.0f;
        }
    car.gearEfficiency = torque, car.brakeGripScale = brakes, car.shifting = shifting;
    return best;
}
static std::string Pi(Driven& d, const Test& test)
{
    uint8_t* const base = d.car.base;
    const uint32_t ratings = lift::Load<uint32_t>(base, 0x829D36CC);
    if (ratings == 0)
        return "none=1";
    const Rater rater{ { base, lift::Load<uint32_t>(base, ratings + 0x530) } };
    const double own = Index(d.car, rater, test.to != 0.0f ? test.to : 1.0f);
    PPCContext& ctx = *t_context;
    ctx.r4.u64 = d.car.at + 0x4E0, ctx.r5.u64 = 0, ctx.r6.u64 = 0, ctx.r7.u64 = 1; // (no car's number: 330 has a network to itself)
    ctx.f1.f64 = 0.0, ctx.f2.f64 = 1.0;
    ctx.r3.u64 = rater.at;
    sub_825B7080(ctx, base);
    ctx.fpscr.disableFlushMode();
    const double game = ctx.f1.f64;
    std::string s = Text("pi=%.9f game=%.9f mass=%.2f frontweight=%.3f driven=%u power=%.1f torquescale=%.3f in=", own, game, d.car.mass * 100.0f, d.car.frontWeight, d.car.driven, d.car.mostPower, d.data.torqueScale);
    for (const double v : Measures(d.car, rater))
        s += Text("%.6f,", v);
    return s;
}

// A file of tests on the race's cars. False if it asks to end
static bool Answer(World world, const World::List& cars, const std::string& questions, const std::string& answers)
{
    const Car first{ { world.base, cars[0] } };
    std::ifstream in(questions);
    std::vector<Test> tests;
    for (std::string line; std::getline(in, line);)
    {
        std::istringstream words(line);
        Test t;
        words >> t.name >> t.kind;
        if (t.name.empty() || (t.kind.empty() && t.name != "end"))
            continue;
        for (std::string word; words >> word;)
        {
            const float v = std::strtof(word.c_str() + word.find('=') + 1, nullptr);
            const auto own = [&](const char* name, float& to) { return word.rfind(name, 0) == 0 ? to = v, true : false; };
            if (!own("speed=", t.speed) && !own("to=", t.to) && !own("pedal=", t.pedal) && !own("time=", t.time) && !own("warm=", t.warm) && !own("stick=", t.stick) && !own("runs=", t.runs) && !own("only=", t.only))
                t.settings.push_back(word);
        }
        tests.push_back(t);
    }
    if (tests.empty() || tests[0].name == "end")
        return false;
    const std::string part = answers + ".part"; // (it gets its name when it is complete)
    std::FILE* const out = std::fopen(part.c_str(), "w");
    if (!out)
        return false;
    Log("proving: %u tests on %u cars", unsigned(tests.size()), cars.count);
    t_testing = true;
    // what most wheels drive on now
    uint32_t wheels[256] = {};
    uint8_t surface = 0;
    for (uint32_t i = 0; i < cars.count * 4; i++)
        if (const Wheel wheel = Car{ { world.base, cars[i / 4] } }.wheel(i % 4); wheel.touching && ++wheels[wheel.contactData.surface] > wheels[surface])
            surface = wheel.contactData.surface;
    for (uint32_t i = 0; i < 40; i++)
        if (const Surface s = first.surfaces[i]; wheels[i] != 0 || i == surface)
            Log("proving: %u wheels on surface %u: grip %.3f, bumps %.4f m, %.2f a metre, drag %.4f-%.4f%s", wheels[i], i, s.grip, s.bumpHeight, s.bumpsPerMetre, s.dragForwardSlow, s.dragForwardFast,
                i == surface ? " <- this one" : "");
    static const Ground ground(world.base, surface);
    for (uint32_t i = 0; i < cars.count; i++)
    {
        const Car real{ { world.base, cars[i] } };
        const auto from = s_data.find(real.at);
        if (from == s_data.end())
        {
            Log("proving: car %u at %08X was never seen set up", i, real.at);
            continue;
        }
        for (const Test& test : tests)
        if (test.only < 0.0f || uint32_t(test.only) == i)
        for (uint32_t run = 0; run < uint32_t(test.runs); run++) // (each with its own chances: tyres' juddering, gusts)
        {
            Driven d(ground, real, from->second, test);
            lift::Store<uint32_t>(world.base, d.car.at + Car::kRandom, 12345678 + run * 7919);
            const std::string found = test.kind == "brake" ? Brake(d, test) : test.kind == "launch" ? Launch(d, test) : test.kind == "corner" ? Corner(d, test)
                : test.kind == "turn" ? Turn(d, test) : test.kind == "trace" ? Trace(d, test) : test.kind == "exit" ? Exit(d, test) : test.kind == "pi" ? Pi(d, test) : test.kind == "grip" ? Grip(d, test) : Show(d, test);
            std::fprintf(out, "%u\t%s\t%s\t%s inair=%.4f\n", i, test.name.c_str(), test.kind.c_str(), found.c_str(), double(d.off) / std::max(d.wheelFrames, 1u));
        }
        std::fflush(out);
    }
    t_testing = false;
    std::fclose(out);
    std::remove(answers.c_str());
    std::rename(part.c_str(), answers.c_str());
    return true;
}

void Run(World world)
{
    static bool done = false;
    LapLog(world);
    KeepOthersAway(world);
    if (!Tests())
        return;
    const World::List cars = world.cars();
    if (done) // how often the race's own wheels are off the ground
    {
        static uint32_t frames = 0, off = 0, of = 0;
        for (uint32_t i = 0; i < cars.count; i++, of += 4)
            off += 4 - Car{ { world.base, cars[i] } }.wheelsTouching();
        if (++frames % 600 == 0)
            Log("proving: the race's own wheels are off the ground %.2f%% of the time", 100.0 * off / of);
        return;
    }
    if (cars.count < 2) // (while it loads, the game drives a car round a world of its own to learn what it can do)
        return;
    const Car first{ { world.base, cars[0] } };
    if (first.clutchTime < 0.0f || Length(first.velocity) < 15.0f) // (the race is on)
        return;
    done = true;
    const char* const results = std::getenv("FM2_PROVING_OUT");
    const std::string file = results ? results : "out/proving.tsv";
    Answer(world, cars, Tests(), file);
    for (int next = 1; std::getenv("FM2_PROVING_FOLLOW"); next++)
    {
        const std::string number = "." + std::to_string(next), name = Tests() + number;
        while (!std::ifstream(name).good())
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        if (!Answer(world, cars, name, file + number))
            break;
    }
    Log("proving: done");
}
} // namespace physics::proving
