#pragma once
#include "CombatCue.h"
#include "cocos2d.h"
#include <array>
#include <cmath>

// All graphics live under a portrait or in the scene's disposable effects
// layer. No scheduler touches the model, input bindings, or an external node.
namespace combatfx
{
using namespace cocos2d;
using Ink = Color4F;
constexpr float tau = 6.2831853f;
inline const Ink brass{1.f, .69f, .23f, 1.f}, ice{.32f, .9f, 1.f, 1.f}, jade{.62f, 1.f, .19f, 1.f},
    lilac{.78f, .48f, 1.f, 1.f}, red{1.f, .25f, .14f, 1.f}, pearl{1.f, .97f, .79f, 1.f};

inline Ink wash(Ink c, float a)
{
    c.a = a;
    return c;
}
inline Vec2 ray(float angle, float radius)
{
    return {std::cos(angle) * radius, std::sin(angle) * radius};
}
inline Vec2 heart(Node *actor)
{
    return actor->getPosition() + Vec2(0, actor->getContentSize().height * .44f);
}

inline void glint(DrawNode &d, Vec2 p, Ink c, float r)
{
    d.drawDot(p, r * 1.1f, wash(c, .13f));
    d.drawDot(p, r * .6f, wash(c, .32f));
    for (int i = 0; i < 4; ++i)
        d.drawTriangle(p + ray(i * tau / 4, r), p + ray((i + 1) * tau / 4, r * .17f),
                       p + ray((i - 1) * tau / 4, r * .17f), pearl);
}

inline void spray(DrawNode &d, Vec2 p, Ink c, float t, int n, float radius)
{
    for (int i = 0; i < n; ++i)
    {
        Vec2 v = ray(i * tau / n + .2f, radius * (.64f + .18f * (i % 3)));
        Vec2 q = p + v * t - Vec2(0, 12 * t * t);
        d.drawTriangle(q - v * .21f, q + v.getPerp() * .035f, q - v.getPerp() * .035f, i % 3 ? c : pearl);
    }
}

inline void line(DrawNode &d, Vec2 a, Vec2 b, Ink c, float r = 2.f)
{
    if (a.distanceSquared(b) < .01f) return;
    d.drawSegment(a, b, r * 2.4f, wash(c, .17f));
    d.drawSegment(a, b, r, c);
    d.drawSegment(a, b, r * .36f, pearl);
}

inline void slash(DrawNode &d, Vec2 p, Ink c, float t, float slope, float length)
{
    float end = (std::min)(1.f, t * 2.6f);
    Vec2 v = ray(slope, length);
    auto at = [&](float u) { return p + v * (u * 2 - 1) + v.getPerp() * (.57f * u * (1 - u)); };
    for (int i = 1; i <= 9; ++i)
    {
        float u = end * i / 9;
        line(d, at(u - end / 9), at(u), c, .6f + length * .06f * std::sin(3.14159f * u));
    }
    glint(d, at(end), c, 7.f);
    spray(d, p, c, t, 7, length * .82f);
}

inline void shield(DrawNode &d, Vec2 p, float r, Ink c)
{
    Vec2 v[] = {{0, .82f}, {.76f, .57f}, {.61f, -.28f}, {0, -1}, {-.61f, -.28f}, {-.76f, .57f}};
    for (int i = 0; i < 6; ++i)
    {
        Vec2 a = p + v[i] * r, b = p + v[(i + 1) % 6] * r;
        d.drawTriangle(p, a, b, wash(c, .16f));
        line(d, a, b, c, 1.5f);
    }
}

// One draw node per cue, bounded even with custom content and rapid clicks.
template <class Paint> inline void clip(Node *layer, Vec2 origin, float seconds, Paint paint, float delay = 0)
{
    if (layer->getChildrenCount() >= 96) return;
    auto d = DrawNode::create();
    d->setPosition(origin);
    layer->addChild(d, -1);
    auto frame = ActionFloat::create(seconds, 0, 1, [d, paint](float t) {
        d->clear();
        d->setOpacity(static_cast<GLubyte>(255 * (std::min)(1.f, 4.f * (1.f - t))));
        paint(*d, t);
    });
    d->runAction(Sequence::create(DelayTime::create(delay), frame, RemoveSelf::create(), nullptr));
}

inline void card(Node *layer, Node *caster, Node *target, Spell s, bool second)
{
    auto h = heart(caster);
    Vec2 p = target ? heart(target) : h;
    const bool gambler = caster->getName() == "lainly";
    const Ink light = gambler ? ice : brass;
    // A thrown diamond trails the gambler; the warrior cuts a warm crescent.
    clip(layer, h + Vec2(32, 0), .26f, [=](DrawNode &d, float t) {
        if (gambler)
        {
            Vec2 q{34 * t, 15 * std::sin(t * 3.14f)};
            Vec2 axis = ray(t * 3.f, 15.f), side = axis.getPerp() * .54f;
            d.drawTriangle(q - axis, q + side, q + axis, ice);
            d.drawTriangle(q - axis, q - side, q + axis, lilac);
            glint(d, q, ice, 7);
        }
        else
            for (int j = 0; j < 3; ++j)
            {
                Vec2 a = ray(-.95f + 1.9f * t - .13f * j, 37.f);
                line(d, a, ray(-.82f + 1.9f * t - .13f * j, 37.f), light, 2.8f - j * .7f);
            }
    });
    clip(layer, p, .39f, [=](DrawNode &d, float t) {
        const float rise = 1 - (1 - t) * (1 - t);
        const float r = 12 + 25 * rise;
        const Vec2 o = Vec2::ZERO;
        switch (s)
        {
        case Spell::Strike:
            slash(d, o, light, t, .7f, 39);
            break;
        case Spell::Cleave:
            slash(d, o, red, t, -1.09f, 64);
            break;
        case Spell::Twin:
            slash(d, {-5, 0}, brass, t, .79f, 47);
            if (second && t > .32f) slash(d, {4, 0}, ice, (t - .32f) * 1.5f, -.79f, 46);
            break;
        case Spell::Shatter:
            shield(d, o, 35, red);
            slash(d, o, brass, t, 1.85f, 51);
            spray(d, o, brass, t, 14, 57);
            break;
        case Spell::Venom:
            slash(d, o, jade, t, -.64f, 44);
            for (int i = -2; i <= 2; ++i)
                d.drawDot({i * 10.f, -7.f * i - 35 * t * t}, 3, jade);
            break;
        case Spell::Guard:
            shield(d, o, r, ice);
            glint(d, o, ice, 11);
            break;
        case Spell::Wall:
            for (int i = -1; i <= 1; ++i)
                shield(d, {26.f * i, 10.f - std::abs(i) * 11.f}, r * .76f, brass);
            break;
        case Spell::Fan:
        case Spell::Insight:
            for (int i = 0; i < (s == Spell::Fan ? 5 : 2); ++i)
            {
                float a = 1.57f + (s == Spell::Fan ? (i - 2) * .39f : (i - .5f) * .88f) * rise;
                Vec2 v = ray(a, 31), b = v.getPerp() * .31f, q = v * .24f - Vec2(0, 12);
                if (s == Spell::Insight) q.y += 28 * rise;
                d.drawSolidPoly(std::array<Vec2, 4>{q + b, q - b, q + v - b, q + v + b}.data(), 4,
                                wash(lilac, .48f));
                line(d, q + b, q + v + b, ice);
                line(d, q + v + b, q + v - b, pearl);
                glint(d, q + v * .58f, ice, 6);
            }
            break;
        case Spell::Weaken:
            for (int i = 0; i < 3; ++i)
            {
                Vec2 b(0, 26 - i * 14 - 28 * t);
                line(d, b + Vec2(-19, 11), b, lilac);
                line(d, b, b + Vec2(19, 11), lilac);
            }
            break;
        case Spell::Corrode:
            for (int i = 0; i < 11; ++i)
                d.drawCircle(ray(i * 2.4f, 32 * rise) + Vec2(0, 24 * t), 3 + i % 5, 0, 12, false, jade);
            d.drawSolidCircle(o, r, 0, 18, wash(jade, .15f));
            break;
        case Spell::Metal:
            for (int i = 0; i < 6; ++i)
            {
                Vec2 v = ray(i * tau / 6, 58 - 31 * rise);
                line(d, v - v.getPerp() * .47f, v + v.getPerp() * .47f, ice, 4);
            }
            break;
        case Spell::Rage:
            for (int i = -3; i <= 3; ++i)
            {
                Vec2 a(i * 10.f, -31.f);
                d.drawTriangle(a - Vec2(8, 0), a + Vec2(8, 0), a + Vec2(7, r * (2.6f - .42f * std::abs(i))),
                               wash(red, .68f));
            }
            break;
        case Spell::Blades:
            for (int i = 0; i < 8; ++i)
            {
                auto v = ray(i * tau / 8 + t * 1.8f, r);
                d.drawTriangle(v, v + v.getPerp() * .22f, v * 1.6f, pearl);
            }
            break;
        case Spell::Spirit:
            for (int i = -1; i <= 1; ++i)
                line(d, {0, r}, {30.f * i, r - 24}, brass, 3);
            spray(d, o, brass, t, 12, 43);
            break;
        case Spell::Break:
            for (float side : {-1.f, 1.f})
            {
                Vec2 a(side * 22 * t, 0);
                line(d, a + Vec2(0, 27), a + Vec2(9 * side, 1), red);
                line(d, a + Vec2(9 * side, 1), a - Vec2(0, 25), red);
            }
            break;
        case Spell::Execute:
            slash(d, o, red, t, .78f, 58);
            slash(d, o, red, t, -.78f, 58);
            d.drawCircle(o, 53 - 42 * rise, 0, 32, false, red);
            break;
        case Spell::Flick:
            slash(d, o, ice, t, .2f, 30);
            break;
        case Spell::Spark:
            glint(d, o, brass, r);
            spray(d, o, ice, t, 9, 58);
            break;
        case Spell::Link:
            for (int i = -1; i <= 1; ++i)
                d.drawCircle({19.f * i, 8.f * i}, r * .42f, 0, 24, false, 1, .67f, ice);
            glint(d, o, lilac, 11);
            break;
        case Spell::Gamble:
            for (int i = 0; i < 5; ++i)
            {
                Vec2 v = ray(i * tau / 5 + 1.6f * t, 54 - 38 * rise);
                d.drawTriangle(v + Vec2(0, 12), v + Vec2(9, -6), v - Vec2(9, 6), i % 2 ? brass : lilac);
            }
            glint(d, o, pearl, 25 * t);
            break;
        default:
            glint(d, o, light, r * .65f);
            break;
        }
    });
}

constexpr int venomTag = 4610, omenTag = 4611, exitTag = 4612, diveTag = 4613, motionTag = 1820;

inline void pose(Node *a, FiniteTimeAction *action)
{
    if (a->getActionByTag(motionTag)) return;
    action->setTag(motionTag);
    a->runAction(action);
}

// Persistent poses follow authoritative state, including on a gap or late join.
inline void status(Node *actor, const sts::Unit &u)
{
    auto size = actor->getContentSize();
    auto poison = actor->getChildByTag(venomTag);
    const bool sick = poisoned(u);
    if (sick != (poison != nullptr))
    {
        for (auto child : actor->getChildren())
            if (auto sprite = dynamic_cast<Sprite *>(child))
                sprite->setColor(sick ? Color3B(181, 249, 143) : Color3B::WHITE);
        if (poison)
            poison->removeFromParent();
        else
        {
            auto fog = DrawNode::create();
            actor->addChild(fog, 2, venomTag);
            fog->setPosition(size.width * .5f, 12);
            float w = (std::min)(size.width * .4f, 69.f);
            for (int i = 0; i < 5; ++i)
                fog->drawSolidCircle({0, i * 6.f}, w - i * 5, 0, 24, 1, .23f, wash(jade, .13f));
            for (int i = 0; i < 9; ++i)
            {
                auto b = DrawNode::create();
                fog->addChild(b);
                b->drawCircle(Vec2::ZERO, 2.f + i % 4, 0, 12, false, jade);
                b->drawDot({1, 1}, 1, pearl);
                b->setOpacity(0);
                b->runAction(RepeatForever::create(Sequence::create(
                    DelayTime::create(i * .12f), Place::create({(i % 2 ? -1 : 1) * w * (.4f + i * .06f), 0}),
                    Spawn::create(MoveBy::create(1.15f, {i % 2 ? 8.f : -8.f, 67.f + 6 * i}),
                                  Sequence::create(FadeTo::create(.25f, 220), FadeOut::create(.90f), nullptr),
                                  nullptr),
                    nullptr)));
            }
        }
    }
    auto kind = u.hp > 0 && u.intent ? u.intent->kind : sts::IntentKind::Unknown;
    bool stun = kind == sts::IntentKind::Stunned;
    bool dig = kind == sts::IntentKind::Burrow;
    auto mark = actor->getChildByTag(omenTag);
    if (mark && ((!stun && !dig) || mark->getName() != (stun ? "stun" : "dig")))
    {
        mark->removeFromParent();
        mark = nullptr;
    }
    if (mark || (!stun && !dig)) return;
    auto d = DrawNode::create();
    actor->addChild(d, 2, omenTag);
    d->setName(stun ? "stun" : "dig");
    d->setPosition(size.width * .5f, stun ? size.height - 16 : 13);
    if (stun)
    {
        d->drawCircle(Vec2::ZERO, 36, 0, 30, false, 1, .26f, brass);
        for (int i = -1; i <= 1; ++i)
            glint(*d, {i * 31.f, i ? 3.f : -9.f}, brass, 9);
    }
    else
    {
        for (int i = -2; i <= 2; ++i)
        {
            Vec2 a(i * 17.f, 0);
            line(*d, a + Vec2(-6, 7), a, brass);
            line(*d, a, a + Vec2(6, 7), brass);
        }
    }
    d->runAction(
        RepeatForever::create(Sequence::create(FadeTo::create(.45f, 89), FadeTo::create(.45f, 255), nullptr)));
}

inline void arrive(Node *layer, Node *a, float logLeft)
{
    Vec2 feet = a->getPosition();
    a->setOpacity(0);
    a->setPosition(feet + Vec2(0, 30));
    pose(a, Spawn::create(FadeIn::create(.29f), EaseQuadraticActionIn::create(MoveBy::create(.31f, {0, -30})),
                          nullptr));
    // The rightmost of four enemies lands beside the log. Keep the ring
    // and the outermost glints inside the stage even at full expansion.
    const float reach = std::clamp(logLeft - feet.x - 6.f, 0.f, 95.f) / 95.f;
    clip(layer, feet, .72f, [reach](DrawNode &d, float t) {
        const float land = (std::max)(0.f, (t - .43f) / .57f);
        for (int i = -3; i <= 3; ++i)
        {
            float x = i * (9 + 11 * land), y = (175 - std::abs(i) * 15) * (1 - land);
            d.drawTriangle({x - 8, 0}, {x + 8, 0}, {x, y}, wash(brass, .22f));
            d.drawSegment({x, 0}, {x, y + 1}, 1, wash(pearl, .65f));
        }
        if (land > 0)
        {
            d.drawCircle({0, 8}, (22 + 73 * land) * reach, 0, 48, false, 1, .16f, brass);
            for (int i = 0; i < 16; ++i)
                glint(d, {(i - 7.5f) * 12 * land * reach, 6 + (20 + i % 5 * 12) * 4 * land * (1 - land)}, brass, 4);
        }
    });
}

inline void dive(Node *layer, Node *a)
{
    // Crop the standing sprite from the ground up. Its bottom anchor makes
    // the shoulders descend, while a concurrent hit can still move it sideways.
    if (a->getActionByTag(diveTag) || a->getActionByTag(exitTag)) return;
    auto depth = Sequence::create(ScaleTo::create(.14f, 1, .91f), DelayTime::create(.08f),
                                  EaseBackOut::create(ScaleTo::create(.21f, 1)), nullptr);
    depth->setTag(diveTag);
    a->runAction(depth);
    for (auto child : a->getChildren())
    {
        auto sprite = dynamic_cast<Sprite *>(child);
        if (!sprite) continue;
        const auto original = sprite->getTextureRect();
        sprite->runAction(ActionFloat::create(.43f, 0, 1, [sprite, original](float t) {
            auto visible = original;
            const float u = (std::min)({1.f, t / .33f, (1.f - t) / .49f});
            visible.size.height *= 1 - .66f * u * u * (3 - 2 * u);
            sprite->setTextureRect(visible);
        }));
    }
    clip(layer, a->getPosition() + Vec2(0, 7), .48f, [](DrawNode &d, float t) {
        d.drawSolidCircle(Vec2::ZERO, 46, 0, 28, 1, .17f, {.08f, .04f, .02f, .85f});
        for (int i = 0; i < 18; ++i)
        {
            Vec2 p((i - 8.5f) * 6 * t, 4 * t * (1 - t) * (18 + 9 * (i % 6)));
            d.drawTriangle(p + Vec2(0, 10), p + Vec2(-8, 0), p + Vec2(6, -4),
                           i % 2 ? brass : Ink(.55f, .32f, .16f, .9f));
        }
    });
}

// The anticipation, flight and impact share one clock with the victim's
// reaction. Stagger different enemies; a single attack can hit both seats.
constexpr float attackDuration = .35f, contact = .55f, flightTime = attackDuration * contact;
inline void attack(Node *layer, Node *a, Node *victim, int hit, float wait)
{
    const auto &key = a->getName();
    const bool mage = key == "skeleton_mage", slime = key == "slime", boss = key == "gatekeeper";
    Vec2 start = heart(a), delta = heart(victim) - start;
    if (!slime && !mage && !boss && key != "rock_beast")
    {
        clip(
            layer, start, attackDuration,
            [=](DrawNode &d, float t) {
                auto f = (std::min)(1.f, t / contact);
                glint(d, delta * f, pearl, 10);
            },
            wait);
        return;
    }
    if (!hit)
    {
        Vec2 step = mage ? Vec2(0, 9) : slime ? Vec2(-19, 13) : Vec2(-24, 0);
        pose(a, Sequence::create(DelayTime::create(wait), MoveBy::create(.07f, {6, 0}),
                                 MoveBy::create(.10f, step - Vec2(6, 0)), MoveBy::create(.16f, -step), nullptr));
    }
    clip(
        layer, start, attackDuration,
        [=](DrawNode &d, float t) {
            const float f = (std::min)(1.f, t / contact);
            const float impact = (std::max)(0.f, (t - contact) / (1.f - contact));
            if (mage || slime)
            {
                const Ink tint = mage ? lilac : jade;
                auto at = [=](float u) { return delta * u + Vec2(0, (slime ? 46.f : 21.f) * 4 * u * (1 - u)); };
                if (mage)
                {
                    d.drawCircle(Vec2::ZERO, 26 * (1 - t), 0, 24, false, tint);
                    for (int j = 0; j < 3; ++j)
                        glint(d, ray(3 * t + j * tau / 3, 26 * (1 - t)), lilac, 6);
                }
                for (int i = 1; i < 9; ++i)
                {
                    float u = (std::max)(0.f, f - .014f * i);
                    if (mage)
                        line(d, at(u), at(u + .014f), tint, 4 - i * .4f);
                    else
                        d.drawDot(at(u), 8 - i * .85f, wash(tint, .8f));
                }
                glint(d, at(f), tint, 14);
                if (impact > 0) spray(d, delta, tint, impact, 12, 42);
            }
            else if (boss)
            {
                Vec2 tip = delta + Vec2(0, 78 * (1 - f));
                line(d, tip, delta + Vec2(0, 82), red, 6);
                glint(d, tip, brass, 19);
                if (impact > 0) slash(d, delta, brass, impact, -1.2f, 54);
            }
            else
            {
                for (int i = 0; i < 7; ++i)
                {
                    Vec2 q = delta * (std::max)(0.f, f - i * .035f) + Vec2(0, -51 + i % 3 * 8.f);
                    Vec2 tip = q + Vec2(8, 36 - i * 4.f);
                    d.drawTriangle(q + Vec2(-10, 0), q + Vec2(7, 0), tip, Ink(.34f,.22f,.16f,.95f));
                    d.drawTriangle(q + Vec2(-10, 0), q, tip, Ink(.69f,.49f,.32f,.9f));
                    line(d, q + Vec2(-10,0), tip, brass, .85f);
                }
                if (impact > 0) spray(d, delta, brass, impact, 10, 43);
            }
        },
        wait);
}

inline void enemySkill(Node *layer, Node *caster, Node *target, bool guard)
{
    auto p = heart(target);
    if (guard)
    {
        clip(layer, p, .33f, [](DrawNode &d, float t) { shield(d, Vec2::ZERO, 19 + 18 * t, ice); });
        return;
    }
    if (caster == target)
    {
        clip(layer, p, .38f, [](DrawNode &d, float t) {
            for (int i = 0; i < 3; ++i)
                d.drawCircle(Vec2::ZERO, 15 + 30 * t + 7 * i, 0, 25, false, 1, .66f, brass);
        });
        return;
    }
    auto start = heart(caster);
    Ink c = caster->getName() == "slime" ? jade : lilac;
    clip(layer, start, .39f, [=](DrawNode &d, float t) {
        auto f = (std::min)(1.f, t * 1.85f);
        auto q = (p - start) * f;
        for (int i = 0; i < 3; ++i)
            glint(d, q + ray(i * tau / 3 + 9 * t, 16), c, 7);
        if (t > .54f) d.drawCircle(q, 54 * (1 - t), 0, 24, false, c);
    });
}

inline void fall(Node *layer, Node *a)
{
    if (a->getActionByTag(exitTag)) return;
    a->stopActionByTag(diveTag);
    const auto &key = a->getName();
    bool slime = key == "slime", mage = key == "skeleton_mage", boss = key == "gatekeeper";
    a->setOpacity(245);
    auto vanish = Sequence::create(
        DelayTime::create(.10f),
        Spawn::create(FadeOut::create(.23f), ScaleTo::create(.23f, 1, slime ? .06f : .72f), nullptr), nullptr);
    vanish->setTag(exitTag);
    a->runAction(vanish);
    const float radius = (std::min)(a->getContentSize().width * .44f, 69.f);
    clip(layer, a->getPosition() + Vec2(0, 9), slime ? .85f : .55f, [=](DrawNode &d, float t) {
        if (slime)
        {
            float w = radius * (std::min)(1.f, .15f + 3 * t);
            d.drawSolidCircle(Vec2::ZERO, w, 0, 32, 1, .16f, {.16f, .67f, .42f, .9f});
            d.drawCircle(Vec2::ZERO, w, 0, 32, false, 1, .16f, jade);
            d.drawSolidCircle({-.27f * w, 3}, w * .32f, 0, 18, 1, .07f, pearl);
            for (int i = 0; i < 9; ++i)
            {
                float u = (std::min)(1.f, t * 1.85f);
                d.drawDot({(i - 4) * w * .25f * u, 4 * u * (1 - u) * (12 + 9 * (i % 4))}, 2 + i % 3, jade);
            }
            return;
        }
        for (int i = 0; i < 18; ++i)
        {
            float x = std::sin(i * 2.4f) * radius * (.25f + .75f * t);
            float y = boss ? (i % 6) * 16 + 77 * t : (1 - t * t) * (22 + i % 7 * 15);
            Vec2 p(x, y), v = ray(i + t * 6, 6);
            if (mage)
            {
                d.drawSegment(p - v, p + v, 1.8f, pearl);
                for (auto end : {p - v, p + v})
                    d.drawDot(end, 3, pearl);
            }
            else if (boss)
                glint(d, p, i % 2 ? brass : red, 5 + i % 4);
            else
                d.drawTriangle(p - v, p + v, p + v.getPerp() * 1.6f, i % 2 ? brass : Ink(.5f, .34f, .27f, 1));
        }
    });
}
} // namespace combatfx
