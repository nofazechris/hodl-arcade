// license:MIT
// Accel B, Ant Lion and Balloon, converted from crisp-game-lib-games
// (docs/accelb, docs/antlion, docs/balloon), Copyright (c) 2021 ABA Games.
// See LICENSE-ABA-GAMES.txt. The rules and numbers are the originals'.

#include "crisp.h"

#include <algorithm>

namespace aba {
namespace {

using std::cos;
using std::sin;
using std::sqrt;

double clamp(double v, double low, double high) { return std::clamp(v, low, high); }
double wrap(double v, double low, double high)
{
    double const span = high - low;
    double const r = std::fmod(v - low, span);
    return low + (r < 0 ? r + span : r);
}

// Visits each item in order and drops those the function returns true for.
template <class T, class F> void remove(std::vector<T> &items, F gone)
{
    size_t kept = 0;
    for (size_t i = 0; i < items.size(); i++)
        if (!gone(items[i]))
            items[kept++] = std::move(items[i]);
    items.erase(items.begin() + kept, items.end());
}

//**************************************************************************
class AccelB : public Game
{
public:
    explicit AccelB(uint32_t seed) : Game(200, 100, "ACCEL B", "TAP FIRE  HOLD ACCEL", seed) { }

private:
    struct PlayerMissile { Vec pos, vel; std::shared_ptr<Vec> target; double ticks = 0, exTicks = 0, smokeTicks = 0; };
    struct Enemy { std::shared_ptr<Vec> pos; double vx, ma; int fireTicks; };
    struct Missile { std::shared_ptr<Vec> pos; double angle, va, speed, smokeTicks; };
    struct Smoke { Vec pos, vel; double ticks; bool isEnemy; };
    struct Forest { Vec pos, size; };

    Vec player;
    double playerVx = 0, nextEnemyDist = 0;
    int multiplier = 1;
    std::vector<PlayerMissile> playerMissiles;
    std::vector<Enemy> enemies;
    std::vector<Missile> missiles;
    std::vector<Smoke> smokes;
    std::vector<Forest> forests;

    void start() override
    {
        player.set(20, 45);
        playerVx = nextEnemyDist = 0;
        multiplier = 1;
        playerMissiles.clear();
        enemies.clear();
        missiles.clear();
        smokes.clear();
        forests.clear();
        for (int i = 0; i < 7; i++)
            forests.push_back({ Vec(-99 - i * 40, 0), Vec() });
    }

    void fire(std::shared_ptr<Vec> const &target)
    {
        playerMissiles.push_back({ Vec(player.x, player.y + 3), Vec(sqrt(difficulty) * 2), target });
    }

    void update() override
    {
        static const char *const PLANE[] = { "ll", " lllll" };
        static const char *const ENEMY[] = { "   lll", " lllll", "llllll", "   ll" };

        double const scr = (player.x - 20) * 0.1;
        color(YELLOW);
        rect(0, 90, 200, 10);
        color(GREEN);
        for (Forest &f : forests)
        {
            box(f.pos, f.size.x, f.size.y);
            f.pos.x -= scr;
            if (f.pos.x < -99)
            {
                f.pos.x += 300 + rnd(99);
                f.pos.y = rnd(90, 99);
                f.size.set(rnd(30, 50), rnd(5, 9));
            }
        }
        remove(smokes, [&] (Smoke &s) {
            s.pos.add(s.vel);
            s.pos.x -= scr;
            s.vel.mul(0.95);
            color(s.isEnemy && s.ticks < 20 ? LIGHT_RED : LIGHT_BLACK);
            box(s.pos, 3 + cos(s.ticks * 0.03) * 5);
            s.ticks += sqrt(difficulty);
            return s.ticks > 60;
        });
        playerVx += ((isPressed ? 2 : 0.2) * sqrt(difficulty) - playerVx) * 0.2;
        player.x += playerVx - scr;
        color(BLUE);
        character('a', PLANE, 2, player);
        color(PURPLE);
        rect(player.x - 3, player.y, -playerVx * 3, 1);
        if (playerMissiles.empty())
        {
            color(CYAN);
            box(Vec(player.x, player.y + 3), 5, 2);
            if (isJustPressed)
            {
                play(Sound::SELECT);
                multiplier = 1;
                for (Enemy &e : enemies)
                    fire(e.pos);
                for (Missile &m : missiles)
                    fire(m.pos);
            }
        }
        size_t const before = playerMissiles.size();
        remove(playerMissiles, [&] (PlayerMissile &m) {
            m.pos.add(m.vel);
            m.pos.x += sqrt(difficulty) - scr;
            if (m.exTicks > 0)
            {
                if (m.pos.y > 90)
                    m.vel.set();
                m.exTicks += sqrt(difficulty);
                m.vel.mul(0.9);
                color(RED);
                box(m.pos, 3 + cos(m.exTicks * 0.05) * 9);
                return m.exTicks > 30;
            }
            double const d = m.pos.distanceTo(*m.target);
            if (d < 9 || m.pos.y > 95 || m.ticks > 120)
            {
                play(Sound::POWER_UP);
                m.exTicks = 1;
                double const s = m.vel.length();
                m.vel.set().addWithAngle(m.pos.angleTo(*m.target), s);
            }
            double const mv = (sqrt(difficulty) / sqrt(d + 9)) * (m.ticks < 9 ? 0.1 : m.ticks < 20 ? 3 : 1);
            m.vel.addWithAngle(m.pos.angleTo(*m.target), mv);
            m.vel.mul(m.ticks < 20 ? 0.7 : 0.95);
            m.ticks += sqrt(difficulty);
            color(CYAN);
            bar(m.pos, 3, 2, m.vel.angle());
            m.smokeTicks += sqrt(difficulty);
            if (m.smokeTicks > 5)
            {
                smokes.push_back({ m.pos, Vec(m.vel).mul(0.5), 0, false });
                m.smokeTicks -= 5;
            }
            return false;
        });
        if (before > 0 && playerMissiles.empty())
            play(Sound::COIN);

        nextEnemyDist -= scr;
        if (nextEnemyDist < 0)
        {
            Enemy e;
            e.pos = std::make_shared<Vec>(203, random() < 0.5 ? rnd(5, 35) : rnd(55, 85));
            e.vx = rnd(sqrt(difficulty)) * 0.5;
            e.ma = PI + rnds(0.2, PI / 5);
            e.fireTicks = int(std::ceil(rnd(10, 30) / sqrt(difficulty)));
            enemies.push_back(e);
            nextEnemyDist += rnd(40, 60) / difficulty;
        }
        remove(enemies, [&] (Enemy &e) {
            e.pos->x -= e.vx + scr;
            e.fireTicks--;
            if (e.fireTicks == 0)
            {
                play(Sound::LASER);
                missiles.push_back({ std::make_shared<Vec>(e.pos->x, e.pos->y + 3), e.ma, 0, sqrt(difficulty), 0 });
            }
            color(PURPLE);
            if (character('b', ENEMY, 4, *e.pos).colour(RED))
            {
                play(Sound::EXPLOSION);
                particle(*e.pos, 15, 2);
                addScore(multiplier, *e.pos);
                if (multiplier < 64)
                    multiplier *= 2;
                return true;
            }
            if (e.fireTicks > 0)
            {
                color(BLACK);
                bar(Vec(e.pos->x, e.pos->y + 3), 3, 3, e.ma);
            }
            return e.pos->x < -3;
        });
        double const vva = sqrt(difficulty) * 0.0005;
        remove(missiles, [&] (Missile &m) {
            m.pos->addWithAngle(m.angle, m.speed);
            m.pos->x -= scr;
            double const ta = m.pos->angleTo(player);
            double const oy = wrap(ta - m.angle, -PI, PI);
            m.va += (oy > 0 ? 1 : -1) * vva;
            m.angle = clamp(wrap(m.angle + m.va, 0, PI * 2), PI / 4 * 3, PI / 4 * 5);
            color(BLACK);
            Touch const c = bar(*m.pos, 3, 3, m.angle);
            m.smokeTicks += sqrt(difficulty);
            if (m.smokeTicks > 9)
            {
                smokes.push_back({ *m.pos, Vec().addWithAngle(m.angle, m.speed * 0.3), 0, true });
                m.smokeTicks -= 9;
            }
            color(RED);
            if (c.colour(RED))
            {
                play(Sound::HIT);
                particle(*m.pos, 9, 2);
                addScore(multiplier, *m.pos);
                if (multiplier < 64)
                    multiplier *= 2;
                return true;
            }
            else if (c.letter('a'))
            {
                play(Sound::EXPLOSION);
                end();
            }
            if (m.pos->y > 90)
            {
                particle(*m.pos);
                return true;
            }
            return m.pos->x < -3;
        });
    }
};

//**************************************************************************
class AntLion : public Game
{
public:
    explicit AntLion(uint32_t seed) : Game(100, 100, "ANT LION", "HOLD TO WALK", seed) { }

private:
    struct Bar { double angle, av, length, dist, speed; };

    struct { double angle, av, dist, barLength, ticks; std::shared_ptr<Bar> bar; } ant;
    std::vector<std::shared_ptr<Bar>> bars;
    double nextBarTicks = 0, sandTicks = 0;
    int multiplier = 0;

    void start() override
    {
        ant = { PI / 2, 0, 40, 0, 0, nullptr };
        bars.clear();
        nextBarTicks = sandTicks = 0;
        multiplier = 0;
    }

    void update() override
    {
        Vec const cp(50, 50);
        color(LIGHT_YELLOW);
        sandTicks += difficulty;
        arc(cp, wrap(70 - std::fmod(sandTicks / 3, 70.0), 0, 70), 5);
        color(RED);
        text("<", Vec(48 + sin(ticks * 0.1) * 2, 50));
        text(">", Vec(52 - sin(ticks * 0.1) * 2, 50));
        color(BLACK);
        Touch c;
        Vec ap;
        if (!ant.bar)
        {
            if (isPressed)
            {
                play(Sound::HIT);
                ant.ticks += difficulty;
            }
            ap = Vec(cp).addWithAngle(ant.angle, ant.dist);
            ant.av += ((isPressed ? 1 : -1) * 0.02 * difficulty - ant.av) * 0.1;
            ant.angle += ant.av;
            bool const inside = ap.x >= 0 && ap.x < 99 && ap.y >= 0 && ap.y < 99;
            ant.dist -= 0.05 * difficulty * (inside ? 1 : 2);
            c = bar(ap, 3, 3, ant.angle + PI / 2);
            ap.addWithAngle(ant.angle, 3);
            bar(ap, 5, 2, ant.angle + PI / 2, 0.5 + sin(ant.ticks * 0.3) * 0.4);
            ap.addWithAngle(ant.angle, -6);
            bar(ap, 5, 2, ant.angle + PI / 2, 0.5 - sin(ant.ticks * 0.3) * 0.4);
        }
        else
        {
            play(Sound::LASER);
            ant.ticks += difficulty;
            ant.barLength += difficulty * 0.3;
            ant.bar->speed += difficulty * 0.002;
            std::shared_ptr<Bar> const b = ant.bar;
            ant.angle = b->angle;
            ant.dist = b->dist + ant.barLength;
            ap = Vec(cp).addWithAngle(ant.angle, ant.dist);
            c = bar(ap, 3, 4, ant.angle);
            ap.addWithAngle(ant.angle + PI / 2, 3);
            bar(ap, 5, 2, ant.angle, 0.5 + sin(ant.ticks * 0.3) * 0.4);
            ap.addWithAngle(ant.angle + PI / 2, -6);
            bar(ap, 5, 2, ant.angle, 0.5 - sin(ant.ticks * 0.3) * 0.4);
            if (ant.barLength > b->length + 6)
                ant.bar.reset();
        }
        if (c.letter('<') || c.letter('>'))
        {
            play(Sound::EXPLOSION);
            end();
        }
        nextBarTicks--;
        if (nextBarTicks < 0)
        {
            double const length = rnd(10, 30);
            auto b = std::make_shared<Bar>();
            b->angle = rnd(PI * 2);
            b->av = (rnd(0.5, 1) * difficulty * -0.05) / length;
            b->length = length;
            b->dist = 75;
            b->speed = rnd(0.5, 1) * difficulty * 0.2;
            bars.push_back(b);
            nextBarTicks = rnd(150, 180) / difficulty;
        }
        color(BLUE);
        remove(bars, [&] (std::shared_ptr<Bar> &b) {
            b->angle += b->av;
            Vec const p = Vec(cp).addWithAngle(b->angle, b->dist);
            bool const inside = p.x >= 0 && p.x < 99 && p.y >= 0 && p.y < 99;
            b->dist -= b->speed * (inside ? 1 : 5);
            if (bar(p, b->length, 3, b->angle, 0).colour(BLACK) && !ant.bar)
            {
                play(Sound::COIN);
                multiplier += 2;
                addScore(multiplier, ap);
                ant.bar = b;
                ant.barLength = ant.dist - b->dist;
            }
            if (b->dist < 0)
            {
                b->length += b->dist;
                b->dist = 0;
            }
            if (b->length < 0)
            {
                play(Sound::SELECT);
                if (ant.bar == b)
                    ant.bar.reset();
                if (multiplier > 1)
                    multiplier--;
                return true;
            }
            return false;
        });
        color(BLACK);
        text("x" + std::to_string(multiplier), Vec(3, 9));
    }
};

//**************************************************************************
class Balloon : public Game
{
public:
    explicit Balloon(uint32_t seed) : Game(100, 100, "BALLOON", "STEER THE WIND", seed) { }

private:
    struct Bag { Vec p, v; double r; int t; bool isAlive; };
    struct Bonus { Vec p, v; std::shared_ptr<Bag> bl; };

    std::vector<std::shared_ptr<Bag>> balloons;
    std::vector<Bonus> bonuses;
    double addBalloonTicks = 0, addBonusTicks = 0;
    Vec prevInputPos, wind;

    void start() override
    {
        balloons.clear();
        bonuses.clear();
        addBalloonTicks = addBonusTicks = 0;
        prevInputPos = pointer;
        wind.set();
    }

    void update() override
    {
        int multiplier = 1, scoreTotal = 0;
        Vec scorePos;
        addBonusTicks--;
        if (addBonusTicks < 0)
        {
            double const x = rnd(10, 80);
            double const vx = rnds(0.2);
            bonuses.push_back({ Vec(x, -5), Vec(vx, rnd(0.1, 0.25 + difficulty * 0.05)), nullptr });
            addBonusTicks += 50 / difficulty;
        }
        remove(bonuses, [&] (Bonus &b) {
            if (b.bl)
            {
                color(GREEN);
                b.p.add(Vec(b.bl->p).sub(b.p).mul(0.1));
                b.v.add(Vec(b.bl->p).sub(b.p).mul(0.02)).mul(0.95);
            }
            else
            {
                color(YELLOW);
                for (std::shared_ptr<Bag> const &bl : balloons)
                    if (bl->p.distanceTo(b.p) < bl->r * 1.3)
                    {
                        play(Sound::SELECT);
                        b.bl = bl;
                    }
            }
            if ((b.p.x < 0 && b.v.x < 0) || (b.p.x > 99 && b.v.x > 0))
                b.v.x *= -1;
            b.p.add(b.v);
            text("$", b.p);
            if (!b.bl && b.p.y > 99)
            {
                play(Sound::EXPLOSION);
                end();
            }
            if (b.bl && !b.bl->isAlive)
            {
                scoreTotal += multiplier;
                scorePos = b.p;
                multiplier++;
                return true;
            }
            return false;
        });
        if (scoreTotal > 0)
        {
            play(Sound::COIN);
            addScore(scoreTotal, Vec(scorePos.x, scorePos.y + 9));
        }
        color(CYAN);
        Vec o = Vec(pointer).sub(prevInputPos);
        if (o.length() < 9)
            wind.add(o.mul(0.5)).mul(0.5);
        prevInputPos = pointer;
        particle(pointer, 3, wind.length(), wind.angle(), 0.1);
        rect(pointer.x - 1, pointer.y - 1, 2, 2); // where the wind is, for joystick players
        addBalloonTicks--;
        if (addBalloonTicks < 0)
        {
            double const r = 20;
            auto bag = std::make_shared<Bag>();
            bag->p.set(rnd(r, 99 - r), 99 + r);
            bag->v.set(rnds(1));
            bag->r = r;
            bag->t = 0;
            bag->isAlive = true;
            balloons.push_back(bag);
            addBalloonTicks += 200;
        }
        color(GREEN);
        remove(balloons, [&] (std::shared_ptr<Bag> &b) {
            if (pointer.distanceTo(b->p) < b->r)
                b->v.add(wind);
            b->p.add(b->v);
            if ((b->p.x < b->r && b->v.x < 0) || (b->p.x > 99 - b->r && b->v.x > 0))
                b->v.x *= -0.7;
            if (b->p.y > 99 - b->r && b->v.y > 0)
                b->v.y *= -0.7;
            b->v.x *= 0.9;
            b->v.y += (-0.3 - b->v.y) * 0.1;
            b->r *= 1 - b->v.length() * 0.003;
            b->t++;
            double a = b->t * 0.03;
            for (int i = 0; i < 7; i++)
            {
                bar(Vec(b->r).rotate(a).add(b->p), b->r * 0.3, 3, a + PI / 2);
                a += PI * 2 / 7;
            }
            if (b->p.y < b->r || b->r < 9)
            {
                b->isAlive = false;
                particle(b->p);
                return true;
            }
            return false;
        });
    }
};

} // anonymous namespace

std::unique_ptr<Game> create(int index, uint32_t seed)
{
    switch (index)
    {
    case 0: return std::make_unique<AccelB>(seed);
    case 1: return std::make_unique<AntLion>(seed);
    case 2: return std::make_unique<Balloon>(seed);
    default: return nullptr;
    }
}

} // namespace aba
