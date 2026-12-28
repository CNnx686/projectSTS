#include "BattleScene.h"
#include "Audio/GameAudio.h"

#include "MenuUI.h"
#include "Views/EndingPose.h"
#include "Views/BattleUI.h"
#include "Views/CombatFx.h"
#include "Views/CombatantView.h"
#include "Views/EnemyView.h"
#include "Views/HandView.h"
#include "adapters/MockGameData.h"
#include "renderer/CCShaders.h"

#include <algorithm>
#include <array>
#include <deque>
#include <map>
#include <new>
#include <utility>

using namespace cocos2d;

namespace {

// These ellipses are in the fixed 1280 x 720 background, measured from the
// top left. They never follow an actor's breathing, lunge or hit reaction.
void prepareBattleBackdrop(Sprite* background, bool dual) {
    // A returning scene already owns its flipped render texture, even if the
    // engine has since purged unused frames from the cache.
    if (background->isFlippedY())
        return;
    const auto key = dual ? "battle.backdrop.dual" : "battle.backdrop.solo";
    auto cache = SpriteFrameCache::getInstance();
    if (auto frame = cache->getSpriteFrameByName(key)) {
        background->setTexture(frame->getTexture());
        background->setFlippedY(true);
        return;
    }

    // Only bake the original full-size art. Keep the ordinary sprite on
    // unsupported targets or if any part of preparation fails.
    const Size size(1280.f, 720.f);
    if (!background->getContentSize().equals(size) || CC_CONTENT_SCALE_FACTOR() != 1.f ||
        !Configuration::getInstance()->supportsNPOT())
        return;

    static constexpr char fragment[] = R"glsl(
#ifdef GL_ES
precision mediump float;
varying lowp vec4 v_fragmentColor;
#else
varying vec4 v_fragmentColor;
#endif
varying vec2 v_texCoord;
uniform float u_dual;

float veil(vec2 p, vec2 center, vec2 radii)
{
    return 1.0 - smoothstep(0.18, 1.0, length((p - center) / radii));
}

void main()
{
    vec2 p = v_texCoord * vec2(1280.0, 720.0);
    vec4 tex = texture2D(CC_Texture0, v_texCoord);
    gl_FragColor = tex * v_fragmentColor;
    if (p.y <= 78.0 || p.y >= 337.0 || p.x >= 900.0) return;

    float stage = smoothstep(78.0, 128.0, p.y) * (1.0 - smoothstep(278.0, 337.0, p.y));
    float blur, mist;
    vec3 rgb = tex.rgb;
    float grey = 0.0, dim = 0.0;
    if (p.x < 490.0)
    {
        // Keep the outside of the lantern warm. Only the first co-op seat
        // overlaps its flame, so preserve the bright wick in solo play.
        float inside = smoothstep(33.0, 86.0, p.x);
        float wick = veil(p, vec2(94.0, 252.0), vec2(29.0, 40.0));
        float lamp = veil(p, vec2(91.0, 240.0), vec2(129.0, 145.0))
                   * mix(0.36 * (1.0 - wick), inside, u_dual);
        float flag = veil(p, vec2(275.0, 187.0), vec2(98.0, 159.0)) * mix(1.0, 0.62, u_dual);
        float hero = u_dual > 0.5
            ? veil(p, vec2(122.0, 190.0), vec2(161.0, 188.0)) * inside
            : veil(p, vec2(238.0, 202.0), vec2(132.0, 192.0));
        float ally = veil(p, vec2(344.0, 220.0), vec2(145.0, 175.0)) * u_dual;
        blur = max(max(0.76 * hero, 0.41 * ally), max(0.85 * lamp, 0.77 * flag));
        grey = max(0.55 * lamp, 0.46 * flag);
        dim = max((0.35 + 0.16 * wick * u_dual) * lamp, 0.09 * flag);
        mist = max(mix(0.44, 0.51, u_dual) * hero, 0.16 * ally);
    }
    else
    {
        // One shared patch behind the enemy row, regardless of enemy count.
        float wall = veil(p, vec2(715.0, 254.0), vec2(184.0, 149.0)) * smoothstep(144.0, 194.0, p.y);
        blur = 0.76 * wall;
        mist = 0.41 * wall;
    }
    if (blur <= 0.0) return;

    vec2 d = vec2(1.45 / 1280.0, 1.45 / 720.0);
    vec2 e = vec2(d.x, -d.y);
    vec3 soft = (texture2D(CC_Texture0, v_texCoord + d).rgb + texture2D(CC_Texture0, v_texCoord - d).rgb
               + texture2D(CC_Texture0, v_texCoord + e).rgb + texture2D(CC_Texture0, v_texCoord - e).rgb) * 0.25;
    rgb = mix(rgb, soft, stage * blur);
    rgb = mix(rgb, vec3(dot(rgb, vec3(0.2126, 0.7152, 0.0722))), stage * grey);
    rgb *= 1.0 - stage * dim;
    rgb = mix(rgb, vec3(0.48, 0.65, 0.66), stage * mist);
    gl_FragColor = vec4(rgb, tex.a) * v_fragmentColor;
}
)glsl";

    auto program = new (std::nothrow) GLProgram();
    if (!program)
        return;
    program->autorelease();
    if (!program->initWithByteArrays(ccPositionTextureColor_noMVP_vert, fragment) || !program->getProgram() ||
        !program->link())
        return;
    program->updateUniforms();
    auto state = GLProgramState::create(program);
    auto source = Sprite::createWithTexture(background->getTexture());
    if (!state || !source)
        return;
    state->setUniformFloat("u_dual", dual ? 1.f : 0.f);
    source->setGLProgramState(state);
    source->setPosition(size.width * .5f, size.height * .5f);

    auto target = RenderTexture::create(1280, 720);
    if (!target || !target->getSprite())
        return;
    auto texture = target->getSprite()->getTexture();
    if (!texture || !texture->getName() || !texture->getContentSize().equals(size))
        return;
    auto frame = SpriteFrame::createWithTexture(texture, Rect(Vec2::ZERO, size));
    if (!frame)
        return;

    // Queue the offscreen pass before the scene's first draw. Only its texture
    // survives the frame, shared by all battles with the same seating.
    target->beginWithClear(0.f, 0.f, 0.f, 0.f);
    source->visit();
    target->end();
    cache->addSpriteFrame(frame, key);
    background->setTexture(texture);
    background->setFlippedY(true);
}

} // namespace

class CoopBattleData final : public sts::GameData {
public:
    explicit CoopBattleData(std::shared_ptr<LobbyScene::Room> room)
        : room(std::move(room)), slot(this->room->connection.room().localSlot) {}

    std::vector<sts::Character> characters() const override { return room->catalog->characters(); }
    std::optional<sts::Card> card(const sts::CardId& id) const override { return room->catalog->card(id); }
    sts::Pools rewardPools(const std::string& id) const override { return room->catalog->rewardPools(id); }
    sts::Result beginBattle(const sts::BattleInput&) override { return {sts::Error::WrongPhase, {}}; }

    sts::BattleView battleView() const override {
        sts::BattleView view;
        if (!state)
            return view;
        const auto& player = state->players.at(slot);
        view.battleId = state->battleId;
        view.revision = state->revision;
        view.turn = state->round;
        view.energy = player.energy;
        view.playerTurn = state->activeSlot == slot && !player.isDead && !pending;
        view.player = player.unit;
        view.enemies = state->enemies;
        view.hand = player.hand;
        view.drawCount = player.drawCount;
        view.discardCount = player.discardCount;
        view.exhaustCount = player.exhaustCount;
        view.lastEventSeq = sequence;
        return view;
    }

    sts::Result playCard(std::uint64_t battle, std::uint64_t revision, std::uint64_t instance,
                         std::optional<int> target) override {
        if (pending)
            return {sts::Error::WrongPhase, u8"等待房主结算。"};
        const auto result = room->connection.playCard(battle, revision, instance, target);
        pending = result.code == sts::Error::Ok && !room->connection.room().isHost;
        return result;
    }

    sts::Result endTurn(std::uint64_t battle, std::uint64_t revision) override {
        if (pending)
            return {sts::Error::WrongPhase, u8"等待房主结算。"};
        const auto result = room->connection.endTurn(battle, revision);
        pending = result.code == sts::Error::Ok && !room->connection.room().isHost;
        return result;
    }

    std::optional<sts::BattleResult> outcome() const override {
        if (!state || !state->won)
            return std::nullopt;
        return sts::BattleResult{state->battleId, *state->won, state->players.at(slot).unit.hp};
    }

    sts::EventBatch eventsAfter(std::uint64_t id, std::uint64_t cursor) const override {
        sts::EventBatch batch;
        if (!state || state->battleId != id)
            return batch;
        batch.code = sts::Error::Ok;
        batch.battleId = state->battleId;
        batch.revision = state->revision;
        batch.firstAvailable = events.empty() ? 0 : events.front().sequence;
        batch.nextCursor = sequence;
        batch.gap = cursor < reloadCursor || (batch.firstAvailable && cursor < batch.firstAvailable - 1);
        for (const auto& event : events) {
            if (event.sequence > cursor)
                batch.events.push_back(event);
        }
        return batch;
    }

    // Each scene owns one battle. Consume the paired snapshot before accepting
    // another notice, even when one poll delivered several different rounds.
    bool accept(const sts::net::CoopNotice& notice) {
        using Notice = sts::net::Notice;
        if (!notice.snapshot || !notice.battleId || !notice.revision ||
            notice.battleId != notice.snapshot->battleId || notice.revision != notice.snapshot->revision) {
            return false;
        }
        if (state) {
            if (notice.kind != Notice::Updated || notice.battleId != state->battleId ||
                notice.revision <= state->revision || state->won)
                return false;
        } else if (notice.kind != Notice::Started)
            return false;

        if (notice.gap || (state && notice.revision != state->revision + 1)) {
            events.clear();
            // Even an empty window must advance the local cursor and invalidate old effects.
            reloadCursor = ++sequence;
        }
        state = notice.snapshot;
        pending = false;
        for (const auto& entry : notice.events)
            append(entry, *state);
        return true;
    }

    bool localDead() const { return state && state->players.at(slot).isDead; }
    const sts::net::CoopPlayer& player(int seat) const { return state->players.at(seat); }
    std::optional<std::string> relicName(const std::string& id) const override {
        return room->catalog->relicName(id);
    }
    std::string enemyContentId(std::uint64_t id, int unit) const override {
        return state ? state->enemyContentId(id, unit) : std::string{};
    }
    bool current(const sts::BattleView& view) const {
        const auto& live = room->connection.snapshot();
        return !room->connection.room().reconnecting && live && live->battleId == view.battleId &&
               live->revision == view.revision && room->connection.room().localSlot == slot;
    }
    int activeSlot() const { return state ? state->activeSlot : -1; }

    std::shared_ptr<LobbyScene::Room> room;
    const int slot;
    bool pending = false;

private:
    void append(const sts::net::CoopEvent& source, const sts::net::CoopSnapshot& snapshot) {
        using Kind = sts::EventKind;
        const auto name = [&](int id) {
            if (id >= 0 && id < 2)
                return u8"玩家 " + std::to_string(id + 1);
            const auto unit = std::find_if(snapshot.enemies.begin(), snapshot.enemies.end(),
                                           [id](const sts::Unit& enemy) { return enemy.id == id; });
            return unit != snapshot.enemies.end() ? unit->name : std::string(u8"未知单位");
        };
        const auto actor = name(source.source);
        const auto target = name(source.target);
        const auto amount = std::to_string(source.amount);
        const auto add = [&](Kind kind, int value, const std::string& text, const std::string& detail = {}) {
            events.push_back({kind, snapshot.round, source.source, source.target, value, -1, -1, text, detail,
                              snapshot.battleId, snapshot.revision, ++sequence});
            constexpr std::size_t maxEvents = 200;
            if (events.size() > maxEvents)
                events.pop_front();
        };
        if (source.kind == "damage" || source.kind == "poison") {
            auto detail = source.detail;
            if (source.kind == "poison" && detail.rfind("poison;", 0) != 0)
                detail = "poison; " + detail;
            if (source.absorbed > 0)
                detail += u8"（护盾已吸收 " + std::to_string(source.absorbed) + u8"）";
            const auto label = source.kind == "poison"                     ? u8" 中毒失去 "
                               : source.absorbed > 0 && source.amount == 0 ? u8" 全格挡，失去 "
                                                                           : u8" 失去 ";
            add(Kind::Damage, source.amount, target + label + amount + u8" 点生命", detail);
        } else if (source.kind == "block_loss" || source.kind == "block") {
            const bool loss = source.kind == "block_loss";
            add(Kind::Block, loss ? -source.amount : source.amount,
                target + (loss ? u8" 失去 " : u8" 获得 ") + amount +
                    (source.detail == "persistentBlock" ? u8" 点持久盾" : u8" 点护盾"),
                source.detail);
        } else if (source.kind == "turn")
            add(Kind::TurnStart, 0, actor + u8" 开始行动");
        else if (source.kind == "turn_end")
            add(Kind::TurnEnd, 0, actor + u8" 结束行动");
        else if (source.kind == "down")
            add(Kind::Death, 0, target + u8" 已倒下");
        else if (source.kind == "revive")
            add(Kind::Heal, source.amount, target + u8" 复活，生命 " + amount);
        else if (source.kind == "heal")
            add(Kind::Heal, source.amount, target + u8" 恢复 " + amount + u8" 点生命");
        else if (source.kind == "buff" || source.kind == "debuff" || source.kind == "status")
            add(Kind::StatusApplied, source.amount,
                target + " " + CombatantView::statusName(source.detail) + (source.amount > 0 ? " +" : " ") +
                    amount,
                source.detail);
        else if (source.kind == "status_tick")
            add(Kind::StatusTick, source.amount,
                target + " " + CombatantView::statusName(source.detail) + u8" 衰减 " + amount);
        else if (source.kind == "card" || source.kind == "chain") {
            const auto played = card(source.detail);
            if (source.kind == "chain" && !played)
                add(Kind::ChainCast, source.amount, actor + " " + source.detail);
            else
                add(source.kind == "card" ? Kind::CardPlayed : Kind::ChainCast, source.amount,
                    actor + (source.kind == "card" ? u8" 打出「" : u8" 连锁「") +
                        (played ? played->name : source.detail) + u8"」",
                    source.detail);
        } else if (source.kind == "relic" || source.kind == "power") {
            const bool relic = source.kind == "relic";
            const auto id = source.detail.substr(0, source.detail.find(' '));
            const auto ability = card(id == "blades"          ? "thousand_blades"
                                      : id == "chain_enhance" ? "chain_boost"
                                                              : id);
            auto label = relic ? room->catalog->relicName(id).value_or(id) : (ability ? ability->name : id);
            label += source.detail.substr(id.size());
            add(relic ? Kind::RelicTriggered : Kind::PowerTriggered, source.amount,
                actor + (relic ? u8" · 遗物 " : u8" · 能力 ") + label + (source.amount ? " " + amount : ""));
        } else if (source.kind == "victory")
            add(Kind::Victory, 0, u8"战斗胜利");
        else if (source.kind == "defeat")
            add(Kind::Defeat, 0, u8"战斗失败");
        else
            add(Kind::System, source.amount,
                (source.kind == "system" ? u8"战斗" : u8"事件 " + source.kind) +
                    (source.detail.empty() ? "" : u8" · " + source.detail) +
                    (source.amount ? " " + amount : ""));
    }

    std::shared_ptr<const sts::net::CoopSnapshot> state;
    std::deque<sts::BattleEvent> events;
    std::uint64_t sequence = 0;
    std::uint64_t reloadCursor = 0;
};

BattleScene* BattleScene::createScene(std::shared_ptr<sts::GameData> data, Complete onComplete,
                                      Encounter encounter) {
    auto scene = new BattleScene();
    scene->encounter_ = std::move(encounter);
    if (!scene->init(std::move(data), std::move(onComplete))) {
        delete scene;
        return nullptr;
    }
    scene->autorelease();
    return scene;
}

BattleScene* BattleScene::createCoopScene(std::shared_ptr<LobbyScene::Room> room,
                                          const std::vector<sts::net::CoopNotice>& initialNotices) {
    if (!room || !room->connection.snapshot() || room->connection.room().localSlot < 0) {
        return nullptr;
    }
    auto data = std::make_shared<CoopBattleData>(room);
    // Only use the connection to identify the current battle, never to decode a batch.
    const auto id = room->connection.snapshot()->battleId;
    const auto opening =
        std::find_if(initialNotices.begin(), initialNotices.end(), [id](const sts::net::CoopNotice& notice) {
            return notice.kind == sts::net::Notice::Started && notice.battleId == id && notice.snapshot &&
                   notice.snapshot->battleId == id && notice.snapshot->revision == notice.revision;
        });
    if (opening == initialNotices.end() || !data->accept(*opening)) {
        return nullptr;
    }
    auto scene = createScene(data, [room](const sts::BattleResult& result) {
        if (auto lobby = LobbyScene::createScene(room)) {
            lobby->showResult(result.won);
            if (!result.won)
                GameAudio::cue("defeat");
            Director::getInstance()->replaceScene(lobby);
            return sts::Result{};
        }
        return sts::Result{sts::Error::BadResult, u8"无法返回联机大厅。"};
    });
    if (scene) {
        for (auto next = opening + 1; next != initialNotices.end(); ++next)
            scene->applyNotice(*next);
        scene->scheduleUpdate();
    }
    return scene;
}

bool BattleScene::init(std::shared_ptr<sts::GameData> data, Complete onComplete) {
    if (!data || !Scene::init()) {
        return false;
    }

    setOnEnterCallback([] { GameAudio::environment("battle"); });
    data_ = std::move(data);
    coop_ = std::dynamic_pointer_cast<CoopBattleData>(data_);
    onComplete_ = std::move(onComplete);
    if (auto background = BattleUI::background(*this, "battle")) {
        background->setOnEnterCallback(
            [background, dual = coop_ != nullptr] { prepareBattleBackdrop(background, dual); });
    }
    actors_ = Node::create();
    addChild(actors_, -1);
    effects_ = Node::create();
    addChild(effects_, 1);
    log_ = BattleLogView::create();
    log_->setPosition({980.f, 636.f});
    addChild(log_, 2);

    auto drawn =
        EventListenerCustom::create(Director::EVENT_AFTER_DRAW, [this](EventCustom*) { drawn_ = binding_; });
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(drawn, this);
    auto keyboard = EventListenerKeyboard::create();
    keyboard->onKeyReleased = [this](EventKeyboard::KeyCode key, Event*) {
        if (key == EventKeyboard::KeyCode::KEY_ESCAPE)
            cancelTarget();
        else
            applyMockCase(key);
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard, this);
    auto mouse = EventListenerMouse::create();
    mouse->onMouseUp = [this](EventMouse* event) {
        if (event->getMouseButton() == EventMouse::MouseButton::BUTTON_RIGHT &&
            Rect(0.f, 0.f, 1280.f, 720.f).containsPoint({event->getCursorX(), event->getCursorY()}))
            cancelTarget();
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, this);
    render();
    return true;
}

void BattleScene::render() {
    if (panel_)
        panel_->removeFromParent();
    panel_ = Node::create();
    addChild(panel_);
    const auto battle = data_->battleView();
    const TurnStamp stamp{battle.battleId, battle.revision, ++binding_};
    auto batch = data_->eventsAfter(battle.battleId, battle.battleId == logBattle_ ? lastSeen_ : 0);
    if (battle.battleId != logBattle_ || batch.gap) {
        secondPhase_.clear();
        actors_->removeAllChildren();
        effects_->removeAllChildren();
        target_.reset();
    }
    if (target_ && (target_->stamp.battleId != stamp.battleId || target_->stamp.revision != stamp.revision ||
                    !battle.playerTurn))
        target_.reset();
    if (target_)
        target_->stamp = stamp;

    panelText_.beginRedraw();
    drawStage(battle, stamp);
    drawControls(battle, stamp);
    panelText_.endRedraw();
    consumeEvents(battle, std::move(batch));
}

// Keep motion on the illustration only. Slots, labels and hit rectangles never move.
void BattleScene::portrait(const sts::Unit& unit, const std::string& key, bool enemy, Vec2 feet,
                           Size bounds) {
    auto actor = actors_->getChildByTag(unit.id);
    if (actor && (actor->getName() != key || !actor->getContentSize().equals(bounds))) {
        actor->removeFromParent();
        actor = nullptr;
    }
    if (!actor) {
        auto art = ArtManifest::create(
            enemy ? ArtManifest::Category::Enemy : ArtManifest::Category::Character, key, bounds);
        actor = art.node;
        actor->setName(key);
        actor->setAnchorPoint(Vec2::ANCHOR_MIDDLE_BOTTOM);
        actor->setPosition(feet);
        actor->setCascadeOpacityEnabled(true);
        actors_->addChild(actor, 0, unit.id);
        if (art.sprite) {
            const float scale = art.sprite->getScale();
            auto shadow = DrawNode::create();
            shadow->drawSolidCircle(Vec2::ZERO, bounds.width * .4f, 0.f, 36, 1.f, .09f,
                                    {0.02f, 0.04f, 0.05f, .52f});
            shadow->setPosition(bounds.width * .5f, bounds.height * .066f);
            actor->addChild(shadow, -1);
            const float duration = 1.25f + .13f * (unit.id % 3);
            art.sprite->runAction(RepeatForever::create(
                Sequence::create(EaseSineInOut::create(ScaleTo::create(duration, scale, scale * 1.018f)),
                                 EaseSineInOut::create(ScaleTo::create(duration, scale, scale)), nullptr)));
        }
    }
    if (!actor->getActionByTag(combatfx::exitTag) && (!enemy || !actor->getActionByTag(combatfx::motionTag)))
        actor->setOpacity(unit.hp > 0 ? 255 : enemy ? 0 : 84);
    if (!enemy && unit.hp > 0) {
        effects_->removeChildByName("down-" + std::to_string(unit.id));
        actor->setVisible(true);
    }
    combatfx::status(actor, unit);
}

void BattleScene::drawStage(const sts::BattleView& battle, TurnStamp stamp) {
    // Numeric status cells and compact forecasts have a full reading in the
    // footer. Hover temporarily reveals details even while choosing a target.
    const auto inspect = [this](Node* slot) {
        if (dynamic_cast<sts::MockGameData*>(data_.get()))
            return;
        auto tip = Node::create();
        panel_->addChild(tip, 5);
        tip->setPosition(640.f, 12.f);
        auto strip = DrawNode::create();
        strip->drawSolidRect({-620, -12}, {620, 12}, {.025f, .04f, .06f, 1.f});
        tip->addChild(strip);
        panelText_.label(*tip, slot->getName(), 18.f, Vec2::ZERO, {1160.f, 22.f}, BattleUI::mint);
        tip->setVisible(false);
        auto mouse = EventListenerMouse::create();
        mouse->onMouseMove = [slot, tip](EventMouse* event) {
            tip->setVisible(slot->getBoundingBox().containsPoint({event->getCursorX(), event->getCursorY()}));
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, slot);
    };
    const int seats = coop_ ? 2 : 1;
    if (actors_->getChildrenCount() != seats + battle.enemies.size())
        actors_->removeAllChildren();
    for (int seat = 0; seat < seats; ++seat) {
        const auto& unit = coop_ ? coop_->player(seat).unit : battle.player;
        const auto& key = coop_ ? coop_->player(seat).characterId : encounter_.characterId;
        const float x = coop_ ? 129.f + seat * 222.f : 240.f;
        const bool dead = coop_ ? coop_->player(seat).isDead : unit.hp <= 0;
        const bool active = !dead && (coop_ ? coop_->activeSlot() == seat : battle.playerTurn);
        std::string who = coop_ ? "P" + std::to_string(seat + 1) : "";
        if (!coop_ || coop_->slot == seat)
            who += u8" 你";
        if (active)
            who += u8" · 行动中";
        if (dead)
            who += u8" · 已倒下 / 旁观";
        portrait(unit, key, false, {x, coop_ && !seat ? 420.f : 394.f},
                 {coop_ ? 194.f : 264.f, coop_ && !seat ? 207.f : 233.f});
        auto stats = CombatantView::create(panelText_, unit, coop_ ? 210.f : 276.f, who, active);
        stats->setPosition({x - stats->getContentSize().width / 2.f, 228.f});
        panel_->addChild(stats);
        inspect(stats);
    }

    const float count = static_cast<float>(battle.enemies.size());
    if (!count)
        return;
    const float pitch = std::min(260.f, 492.f / count);
    for (std::size_t index = 0; index < battle.enemies.size(); ++index) {
        const auto& enemy = battle.enemies[index];
        const float width = pitch - 12.f;
        const float x = 712.f + (static_cast<float>(index) - (count - 1.f) * .5f) * pitch;
        portrait(enemy, data_->enemyContentId(stamp.battleId, enemy.id), true, {x, 390.f},
                 {width - 8.f, 180.f});
        const bool canTarget = target_ && enemy.hp > 0;
        auto slot = EnemyView::create(panelText_, enemy, width, canTarget);
        slot->setPosition({x, 228.f});
        if (canTarget) {
            slot->addClickEventListener([this, stamp, generation = target_->generation, id = enemy.id](Ref*) {
                if (isCurrent(stamp))
                    confirmTarget(generation, id);
            });
        }
        panel_->addChild(slot, 0, enemy.id);
        inspect(slot);
    }
}

void BattleScene::drawControls(const sts::BattleView& battle, TurnStamp stamp) {
    using namespace BattleUI;
    const bool outcome = data_->outcome().has_value();
    const auto& inventory = coop_ ? coop_->player(coop_->slot).relics : encounter_.relics;
    std::string relics = inventory.empty() ? u8"无遗物" : "";
    for (const auto& id : inventory) {
        if (!relics.empty())
            relics += "  /  ";
        relics += data_->relicName(id).value_or(id);
    }
    std::string turn = coop_ ? u8"双人战斗" : encounter_.stage;
    if (!turn.empty())
        turn += u8"   ·   ";
    turn += u8"回合 " + std::to_string(battle.turn) + u8"   ·   ";
    if (outcome)
        turn += u8"战斗结束";
    else if (coop_ && coop_->localDead())
        turn += u8"旁观";
    else if (coop_ && coop_->pending)
        turn += u8"等待房主";
    else if (battle.playerTurn)
        turn += u8"你的回合";
    else if (coop_)
        turn += u8"等待玩家 " + std::to_string(coop_->activeSlot() + 1);
    else
        turn += u8"敌方行动";

    auto bar = plate(*panel_, {640.f, 677.f}, {1232.f, 54.f});
    for (float x : {286.f, 617.f, 1076.f})
        bar->drawLine({x, 660.f}, {x, 694.f}, Color4F(gold));
    panelText_.label(*panel_,
                     battle.player.name + u8"   " + std::to_string(battle.player.hp) + " / " +
                         std::to_string(battle.player.maxHp),
                     21.f, {155.f, 677.f}, {242.f, 36.f});
    panelText_.label(*panel_, u8"◆  遗物", 17.f, {332.f, 677.f}, {80.f, 30.f}, gold);
    panelText_.label(*panel_, relics, 18.f, {492.f, 677.f}, {232.f, 48.f}, ink, true);
    panelText_.label(*panel_, turn, 22.f, {846.f, 677.f}, {440.f, 46.f}, battle.playerTurn ? mint : gold);

    plate(*panel_, {640.f, 116.f}, {1232.f, 184.f});
    icon(*panel_, "energy", {80.f, 144.f}, 106.f);
    panelText_.label(*panel_, u8"能量", 18.f, {163.f, 172.f}, {65.f, 26.f}, gold);
    panelText_.label(*panel_, std::to_string(battle.energy), 40.f, {163.f, 127.f}, {66.f, 49.f});
    const auto pile = [&](const char* id, const char* title, int n, float x, float y) {
        icon(*panel_, id, {x, y}, 46.f);
        panelText_.label(*panel_, title + std::string(" ") + std::to_string(n), 18.f, {x + 57.f, y},
                         {70.f, 32.f});
    };
    pile("draw_pile", u8"抽牌", battle.drawCount, 81.f, 60.f);
    pile("discard_pile", u8"弃牌", battle.discardCount, 1035.f, 158.f);
    pile("exhaust_pile", u8"消耗", battle.exhaustCount, 1154.f, 158.f);

    auto end = MenuUI::addButton(*panel_, outcome ? u8"继续结算" : u8"结束回合", {1132.f, 76.f});
    end->setContentSize({212.f, 65.f});
    end->setTitleColor(Color3B(gold));
    end->setEnabled((battle.playerTurn || outcome) && !finished_ && !settling_);
    end->addClickEventListener([this, stamp, outcome](Ref*) {
        if (!isCurrent(stamp))
            return;
        target_.reset();
        if (outcome)
            completeBattle();
        else
            handleResult(data_->endTurn(stamp.battleId, stamp.revision));
    });

    const auto selected = target_ ? std::optional<std::uint64_t>(target_->instance) : std::nullopt;
    auto hand = HandView::create(panelText_, battle, *data_, selected,
                                 [this, stamp](const sts::HandCard& card) { pickCard(stamp, card); });
    hand->setPosition({616.f, 104.f});
    panel_->addChild(hand);
    std::string hint = message_;
    if (hint.empty() && dynamic_cast<sts::MockGameData*>(data_.get()))
        hint = u8"样例战斗　F2 能量　F3 护盾　F4 意图　F5 模拟胜利";
    if (!hint.empty())
        panelText_.label(*panel_, hint, 18.f, {640.f, 12.f}, {1200.f, 22.f}, gold);
}

void BattleScene::update(float) {
    if (!coop_ || disconnected_ || finished_) {
        return;
    }
    const auto notices = coop_->room->connection.poll();
    using Notice = sts::net::Notice;
    for (const auto& notice : notices) {
        if (notice.kind == Notice::Paused) {
            // The waiting screen owns the same session. Discard old callbacks and
            // reconstruct a fresh scene from the next authoritative Started pair.
            disconnected_ = true;
            unschedule("battle-complete");
            unschedule("battle-render");
            if (auto lobby = LobbyScene::createScene(coop_->room))
                Director::getInstance()->replaceScene(lobby);
            else
                LobbyScene::leaveWithMessage(*this, coop_->room, u8"无法恢复房间。");
            return;
        }
        if (notice.kind == Notice::Timeout || notice.kind == Notice::Disconnected) {
            disconnected_ = true;
            target_.reset();
            panel_->removeFromParent();
            panel_ = nullptr;
            unschedule("battle-complete");
            unschedule("battle-render");
            effects_->removeAllChildren();
            LobbyScene::leaveWithMessage(*this, coop_->room,
                                         notice.kind == Notice::Timeout ? u8"对方连接超时。"
                                                                        : u8"与队友的连接已断开。");
            return;
        }
        applyNotice(notice);
    }
}

void BattleScene::applyNotice(const sts::net::CoopNotice& notice) {
    if (coop_->accept(notice)) {
        // Poll runs outside the click dispatch. Drain this revision now, before
        // the next snapshot can replace a gap or mask a later incremental hit.
        unschedule("battle-render");
        message_.clear();
        checkOutcome();
        render();
    } else if (notice.kind == sts::net::Notice::Rejected && notice.battleId == logBattle_ &&
               notice.revision == coop_->battleView().revision) {
        coop_->pending = false;
        message_ = notice.result.message.empty() ? u8"房主拒绝了当前操作。" : notice.result.message;
        redraw();
    }
}

void BattleScene::consumeEvents(const sts::BattleView& battle, sts::EventBatch batch) {
    const bool newBattle = logBattle_ != battle.battleId;
    if (newBattle) {
        secondPhase_.clear();
        celebrated_ = false;
        logBattle_ = battle.battleId;
        lastSeen_ = 0;
    }
    if (batch.code != sts::Error::Ok || batch.battleId != battle.battleId ||
        batch.revision != battle.revision) {
        if (newBattle) {
            log_->showEvents({}, true);
        }
        return;
    }
    if (!coop_ && !dynamic_cast<sts::MockGameData*>(data_.get())) {
        for (auto& event : batch.events) {
            using Kind = sts::EventKind;
            if (event.kind == Kind::PowerTriggered && !event.detail.empty()) {
                const auto ability = data_->card(event.detail);
                event.text += u8" · " + (ability ? ability->name : event.detail);
            } else if (event.kind == Kind::Block || event.kind == Kind::Damage ||
                       event.kind == Kind::StatusApplied || event.kind == Kind::StatusTick) {
                const auto unit =
                    std::find_if(battle.enemies.begin(), battle.enemies.end(),
                                 [&](const sts::Unit& enemy) { return enemy.id == event.target; });
                const auto name = unit == battle.enemies.end() ? battle.player.name : unit->name;
                const auto label = event.kind == Kind::StatusApplied || event.kind == Kind::StatusTick
                                       ? CombatantView::statusName(event.detail)
                                       : event.text;
                event.text = name + " · " + label + " " + std::to_string(event.value);
            }
        }
    }
    log_->showEvents(batch.events, newBattle || batch.gap);
    if (newBattle && !batch.gap && battle.revision == 1) {
        for (const auto& enemy : battle.enemies) {
            auto actor = actors_->getChildByTag(enemy.id);
            if (actor && enemy.hp > 0 && actor->getName() == "gatekeeper") {
                combatfx::arrive(effects_, actor, log_->getPositionX());
                GameAudio::cue("gatekeeper_arrival");
            }
        }
    }
    if (!newBattle && !batch.gap) {
        const bool terminal = data_->outcome().has_value();
        if (terminal) {
            // Make room for final totals, without cutting off another player's
            // confirmed cast in the same poll. Graphics have negative tags.
            const auto children = effects_->getChildren();
            for (auto node : children)
                if (node->getTag() >= 0)
                    node->removeFromParent();
        }
        std::map<int, float> starts;
        std::map<std::pair<int, int>, int> hits;
        const auto isEnemy = [&battle](int id) {
            return std::any_of(battle.enemies.begin(), battle.enemies.end(),
                               [id](const sts::Unit& u) { return u.id == id; });
        };
        const auto events = combatfx::cues(batch, battle, lastSeen_, false);
        for (const auto& e : events) {
            if (isEnemy(e.actor) && e.kind == sts::EventKind::Damage && !combatfx::tick(e))
                starts.emplace(e.actor, .085f * (std::min)(3, static_cast<int>(starts.size())));
        }
        // Delayed audio belongs to the same effects layer as the flight.
        // A gap, disconnect or scene exit discards unplayed callbacks only.
        auto sound = [this](std::string key, float wait = 0.f, float level = .74f) {
            if (wait <= 0.f) {
                GameAudio::cue(key, level);
                return;
            }
            auto timer = Node::create();
            effects_->addChild(timer, 0, -2);
            timer->runAction(Sequence::create(DelayTime::create(wait),
                                              CallFunc::create([key, level] { GameAudio::cue(key, level); }),
                                              RemoveSelf::create(), nullptr));
        };
        auto phaseTwo = [this](int id) {
            return std::find(secondPhase_.begin(), secondPhase_.end(), id) != secondPhase_.end();
        };
        int chains = 0;
        std::map<int, float> lastImpact;
        std::map<std::uint64_t, float> impacts;
        for (std::size_t i = 0; i < events.size(); ++i) {
            const auto& e = events[i];
            using K = sts::EventKind;
            auto source = e.actor < 0 ? nullptr : actors_->getChildByTag(e.actor);
            auto target = e.target < 0 ? nullptr : actors_->getChildByTag(e.target);
            if (source && e.kind == K::CardPlayed) {
                const auto spell = combatfx::spell(e.detail);
                sound(spell == combatfx::Spell::Generic ? "strike"
                                                        : e.detail.substr(0, e.detail.find(u8"；")));
                if (spell == combatfx::Spell::Twin && combatfx::secondStrike(events, i))
                    sound("second", .165f);
                combatfx::card(effects_, source, target, spell,
                               spell == combatfx::Spell::Twin && combatfx::secondStrike(events, i));
            }
            if (e.kind == K::ChainCast && chains < 5) {
                ++chains;
                sound("chain", .115f * chains, .72f * std::pow(.8f, static_cast<float>(chains - 1)));
            }
            if (target && combatfx::tick(e))
                sound("poison", .04f);
            if (target && combatfx::tick(e))
                combatfx::clip(effects_, combatfx::heart(target), .33f, [](DrawNode& d, float t) {
                    d.drawCircle(Vec2::ZERO, 39.f - 31.f * t, 0, 24, false, combatfx::jade);
                    combatfx::spray(d, Vec2::ZERO, combatfx::jade, t, 10, 45);
                });
            else if (source && target && isEnemy(e.actor) && e.kind == K::Damage) {
                int& hit = hits[{e.actor, e.target}];
                const float wait = starts.at(e.actor) + .095f * (std::min)(hit, 2);
                combatfx::markImpact(events, i, wait + combatfx::flightTime, impacts);
                if (hit < 3) {
                    combatfx::attack(effects_, source, target, hit, wait);
                    const auto& key = source->getName();
                    if (key == "slime" || key == "skeleton_mage" || key == "rock_beast" ||
                        key == "gatekeeper")
                        sound(key == "gatekeeper" && phaseTwo(e.actor) ? "gatekeeper_crush" : key + "_attack",
                              wait, hit ? .48f : .71f);
                }
                ++hit;
            }
            if (e.kind == K::Damage && !combatfx::tick(e)) {
                const float delay = impacts.count(e.sequence) ? impacts.at(e.sequence) : .075f;
                lastImpact[e.target] = delay;
                if (i > 0 && events[i - 1].kind == K::Block && events[i - 1].target == e.target &&
                    events[i - 1].actor == e.actor && events[i - 1].value < 0)
                    sound("block", delay, .56f);
                else if (!isEnemy(e.target) && target && target->getOpacity() == 255)
                    sound("hurt", delay, .48f);
            }
            if (target && target->getName() == "rock_beast" && combatfx::burrows(e)) {
                sound("rock_beast_burrow");
                combatfx::dive(effects_, target);
            } else if (source && target && isEnemy(e.actor) &&
                       (e.kind == K::StatusApplied || (e.kind == K::Block && e.value > 0) ||
                        (e.kind == K::Block && e.value < 0 && source->getName() == "slime" &&
                         !starts.count(e.actor)))) {
                const bool guard = e.kind == K::Block && e.value > 0;
                combatfx::enemySkill(effects_, source, target, guard);
                const auto& key = source->getName();
                if (key == "rock_beast" && e.kind == K::StatusApplied && e.actor == e.target)
                    sound("rock_beast_buff");
                else if (key == "slime" || key == "skeleton_mage" || key == "gatekeeper")
                    sound(key + (guard ? "_defend" : "_debuff"));
            }
            if (target && e.kind == K::Death) {
                if (isEnemy(e.target)) {
                    const auto& key = target->getName();
                    if (key == "slime" || key == "skeleton_mage" || key == "rock_beast" ||
                        key == "gatekeeper")
                        sound(key + "_fall", std::max(.15f, lastImpact[e.target]));
                    combatfx::fall(effects_, target);
                } else {
                    sound("down", lastImpact[e.target]);
                    if (coop_ && target->getOpacity() < 255) {
                        const auto name = "down-" + std::to_string(e.target);
                        effects_->removeChildByName(name);
                        if (auto pose = EndingPose::play(*effects_, target->getName(), false, true,
                                                         target->getPosition(), 202)) {
                            pose->setName(name);
                            pose->runAction(Sequence::create(DelayTime::create(1.25f),
                                                             FadeTo::create(.46f, 105), nullptr));
                            target->setVisible(false);
                        }
                    }
                }
            }
        }
        for (const auto& enemy : battle.enemies) {
            if (enemy.intent && enemy.intent->kind == sts::IntentKind::Stunned &&
                data_->enemyContentId(battle.battleId, enemy.id) == "gatekeeper" && !phaseTwo(enemy.id)) {
                secondPhase_.push_back(enemy.id);
                sound("gatekeeper_stun", .1f);
            }
        }
        auto totals =
            terminal ? combatfx::cues(batch, battle, lastSeen_, true) : std::vector<sts::BattleEvent>{};
        if (terminal)
            std::stable_partition(totals.begin(), totals.end(),
                                  [](const sts::BattleEvent& e) { return e.kind == sts::EventKind::Damage; });
        for (const auto& e : terminal ? totals : events) {
            auto impact = impacts.find(e.sequence);
            showEffect(e, impact == impacts.end() ? 0.f : impact->second);
        }
    }
    lastSeen_ = batch.nextCursor;
}

void BattleScene::showEffect(const sts::BattleEvent& event, float impactDelay) {
    using Kind = sts::EventKind;
    const bool card = event.kind == Kind::CardPlayed || event.kind == Kind::ChainCast;
    const int id = card ? event.actor : event.target;
    if (id < 0)
        return;
    auto actor = actors_->getChildByTag(id);
    if (!actor)
        return;
    std::string text;
    auto color = BattleUI::gold;
    constexpr int motion = 1820;
    if (card) {
        if (!actor->getActionByTag(motion)) {
            const Vec2 step = actor->getName() == "lainly" ? Vec2(10, 7) : Vec2(17, 0);
            auto dash = Sequence::create(MoveBy::create(.09f, step), MoveBy::create(.16f, -step), nullptr);
            dash->setTag(motion);
            actor->runAction(dash);
        }
        if (event.kind == Kind::CardPlayed) {
            // A confirmed play lights the acting portrait once. Chain casts
            // keep their own text, and replacing actors on a gap clears the glow.
            constexpr int flash = 1821;
            int count = 1;
            if (auto previous = actor->getChildByTag(flash)) {
                count += previous->getLocalZOrder();
                previous->removeFromParent();
            }
            auto light = DrawNode::create();
            const auto bounds = actor->getContentSize();
            light->setPosition(bounds.width * .5f + 38.f, bounds.height * .62f);
            for (int ring = 1; ring <= 10; ++ring)
                light->drawDot(Vec2::ZERO, 3.6f * ring, {1.f, .78f, .36f, .07f});
            for (float side : {-1.f, 1.f}) {
                light->drawTriangle({-2.f, 0.f}, {2.f, 0.f}, {0.f, side * 16.f}, {1.f, .96f, .72f, .9f});
                light->drawTriangle({0.f, -2.f}, {0.f, 2.f}, {side * 11.f, 0.f}, {1.f, .96f, .72f, .9f});
            }
            light->setOpacity(0);
            actor->addChild(light, count, flash);
            if (count > 1) {
                light->setCascadeOpacityEnabled(true);
                BattleUI::label(*light, u8"出牌 ×" + std::to_string(count), 17.f, {0, 18.f}, {86.f, 21.f},
                                BattleUI::gold);
            }
            light->runAction(Sequence::create(FadeTo::create(.05f, 220), FadeOut::create(.15f),
                                              RemoveSelf::create(), nullptr));
            return;
        }
        text = u8"连锁";
    } else if (event.kind == Kind::Damage && event.value > 0) {
        if (!actor->getActionByTag(motion)) {
            auto shake = Sequence::create(DelayTime::create(impactDelay), MoveBy::create(.04f, {4.f, 0.f}),
                                          MoveBy::create(.07f, {-8.f, 0.f}), MoveBy::create(.04f, {4.f, 0.f}),
                                          nullptr);
            shake->setTag(motion);
            actor->runAction(shake);
        }
        const bool poison = event.detail.rfind("poison;", 0) == 0;
        color = poison ? Color4B(175, 255, 118, 255) : Color4B(255, 142, 131, 255);
        text = (poison ? u8"中毒 -" : "-") + std::to_string(event.value);
    } else if (event.kind == Kind::Block || event.kind == Kind::Heal || event.kind == Kind::StatusApplied) {
        if (event.kind == Kind::Block) {
            text = u8"盾";
            color = Color4B(147, 223, 255, 255);
        } else {
            text = event.kind == Kind::Heal ? u8"生命" : CombatantView::statusName(event.detail);
            color = BattleUI::mint;
        }
        text += (event.value > 0 ? " +" : " ") + std::to_string(event.value);
    } else
        return;

    // Several confirmed revisions can arrive before a prior float has faded.
    // Reserve a row for its lifetime, including across polls and redraws.
    int index = 0;
    for (auto child : effects_->getChildren())
        if (child->getTag() == id)
            index = std::max(index, child->getLocalZOrder() + 1);
    // Place short counters along the outside of each fixed slot. The
    // center and the ground must stay legible during dives and deaths.
    const float width = actor->getContentSize().width;
    const bool enemy = id >= (coop_ ? 2 : 1);
    auto popup = Node::create();
    effects_->addChild(popup, index, id);
    auto label = BattleUI::label(*popup, text, 22.f, Vec2::ZERO, {std::min(112.f, width - 8.f), 25.f}, color);
    const float span = label->getContentSize().width * label->getScale() + 8.f;
    const float side = enemy ? 1.f : -1.f;
    const float dx = side * std::max(0.f, (width - span) * .5f - 4.f);
    const float y = 137.f - (index % 4) * 31.f;
    popup->setPosition(actor->getPosition() + Vec2(dx, y));
    auto shade = DrawNode::create();
    shade->drawSolidRect({-span * .5f, -12.f}, {span * .5f, 12.f}, {.025f, .04f, .06f, .68f});
    popup->addChild(shade, -1);
    popup->setVisible(false);
    popup->setCascadeOpacityEnabled(true);
    popup->runAction(Sequence::create(DelayTime::create((index / 4) * .55f + impactDelay), Show::create(),
                                      MoveBy::create(.32f, {0.f, 9.f}), FadeOut::create(.2f),
                                      RemoveSelf::create(), nullptr));
}

void BattleScene::cancelTarget() {
    if (!target_ || !isCurrent(target_->stamp))
        return;
    target_.reset();
    message_.clear();
    redraw();
}

void BattleScene::redraw() {
    // A widget can still be dispatching its click while the action mutates state.
    scheduleOnce([this](float) { render(); }, 0.f, "battle-render");
}

bool BattleScene::isCurrent(TurnStamp stamp) {
    if (finished_ || settling_ || disconnected_ || !isRunning() ||
        Director::getInstance()->getRunningScene() != this) {
        return false;
    }
    const auto now = data_->battleView();
    // Mouse events can straddle both an authoritative update and a widget rebuild.
    // A binding is usable only after that panel has actually been drawn.
    if (stamp.binding != binding_ || stamp.binding != drawn_)
        return false;
    if (now.battleId != stamp.battleId || now.revision != stamp.revision || (coop_ && !coop_->current(now))) {
        target_.reset();
        message_ = u8"战斗状态已更新，请重新选择。";
        redraw();
        return false;
    }
    return true;
}

void BattleScene::pickCard(TurnStamp stamp, const sts::HandCard& handCard) {
    if (!isCurrent(stamp)) {
        return;
    }
    const auto now = data_->battleView();
    const auto card = data_->card(handCard.card);
    if (!now.playerTurn || !card || card->cost > now.energy) {
        target_.reset();
        if (coop_ && coop_->localDead()) {
            message_ = u8"你已倒下，等待队友。";
        } else if (coop_ && coop_->pending) {
            message_ = u8"等待房主结算。";
        } else if (!now.playerTurn) {
            message_ = coop_ ? u8"当前是队友回合。" : u8"当前不是玩家回合。";
        } else if (!card) {
            message_ = u8"卡牌资料不可用。";
        } else {
            message_ =
                u8"能量不足，需要 " + std::to_string(card->cost) + u8"，当前 " + std::to_string(now.energy);
        }
        redraw();
        return;
    }

    if (card->target == sts::Target::Enemy) {
        if (target_ && target_->instance == handCard.instance) {
            cancelTarget();
            return;
        }
        target_ = TargetSelection{stamp, handCard.instance, ++selectionGeneration_};
#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
        message_ = u8"轻点敌人攻击，再点原牌或按返回键取消。";
#else
        message_ = u8"请选择一个敌人。右键、Esc 或再点一次取消。";
#endif
        redraw();
        return;
    }
    playCard(stamp, handCard.instance, std::nullopt);
}

void BattleScene::confirmTarget(std::uint64_t generation, int target) {
    if (!target_ || target_->generation != generation)
        return;
    const auto view = data_->battleView();
    if (!view.playerTurn ||
        std::none_of(view.enemies.begin(), view.enemies.end(),
                     [target](const sts::Unit& enemy) { return enemy.id == target && enemy.hp > 0; }))
        return;
    playCard(target_->stamp, target_->instance, target);
}

void BattleScene::playCard(TurnStamp stamp, std::uint64_t instance, std::optional<int> target) {
    if (isCurrent(stamp)) {
        target_.reset();
        handleResult(data_->playCard(stamp.battleId, stamp.revision, instance, target));
    }
}

void BattleScene::handleResult(const sts::Result& result) {
    if (result.code != sts::Error::Ok) {
        message_ = result.message.empty() ? u8"当前无法完成操作。" : result.message;
        redraw();
        return;
    }

    ++binding_; // Retire every callback on the submitted panel, including a queued guest action.
    message_ = coop_ && coop_->pending ? u8"等待房主结算。" : "";
    checkOutcome();
    redraw();
}

void BattleScene::checkOutcome() {
    const auto result = data_->outcome();
    if (result && !settling_) {
        settling_ = true;
        const bool shortWin = result->won && !encounter_.boss && !celebrated_;
        const bool teamLoss = coop_ && !result->won && !celebrated_;
        celebrated_ = true;
        if (shortWin) {
            scheduleOnce(
                [this](float) {
                    if (disconnected_ || !settling_)
                        return;
                    GameAudio::cue("victory");
                    const auto battle = data_->battleView();
                    for (int i = 0; i < (coop_ ? 2 : 1); ++i) {
                        const auto& unit = coop_ ? coop_->player(i).unit : battle.player;
                        auto actor = actors_->getChildByTag(unit.id);
                        if (!actor || unit.hp <= 0)
                            continue;
                        if (EndingPose::play(*effects_, actor->getName(), true, true, actor->getPosition(),
                                             coop_ ? 202.f : 252.f))
                            actor->setVisible(false);
                    }
                },
                .36f, "battle-salute");
        }
        scheduleOnce([this](float) { completeBattle(); },
                     shortWin   ? 2.51f
                     : teamLoss ? 2.52f
                                : .86f,
                     "battle-complete");
    }
}

void BattleScene::completeBattle() {
    settling_ = false;
    if (finished_ || disconnected_ || Director::getInstance()->getRunningScene() != this) {
        return;
    }
    const auto outcome = data_->outcome();
    if (!outcome) {
        redraw();
        return;
    }
    finished_ = true;
    if (onComplete_) {
        const auto completed = onComplete_(*outcome);
        if (completed.code == sts::Error::Ok) {
            return;
        }
        finished_ = false;
        message_ = completed.message;
    } else {
        message_ = u8"战斗已结束。";
    }
    redraw();
}

void BattleScene::applyMockCase(EventKeyboard::KeyCode key) {
    auto mock = dynamic_cast<sts::MockGameData*>(data_.get());
    if (!mock || finished_ || settling_ || Director::getInstance()->getRunningScene() != this) {
        return;
    }

    using Key = EventKeyboard::KeyCode;
    using Kind = sts::IntentKind;
    static const std::array<sts::Intent, 8> intents{{{Kind::Attack, 3, 2, 0, 0, {}},
                                                     {Kind::Attack, 7, 1, 0, 0, {}},
                                                     {Kind::Defend, 0, 0, 5, 0, {}},
                                                     {Kind::Buff, 0, 0, 0, 2, u8"力量"},
                                                     {Kind::Debuff, 0, 0, 0, 1, u8"虚弱"},
                                                     {Kind::Burrow, 0, 0, 8, 0, {}},
                                                     {Kind::Stunned, 0, 0, 0, 0, {}},
                                                     {Kind::Unknown, 0, 0, 0, 0, {}}}};

    switch (key) {
    case Key::KEY_F2:
        mockEnergy_ = 1 - mockEnergy_;
        break;
    case Key::KEY_F3:
        mockShield_ = (mockShield_ + 1) % 4;
        break;
    case Key::KEY_F4:
        mockIntent_ = (mockIntent_ + 1) % intents.size();
        break;
    case Key::KEY_F5:
        target_.reset();
        handleResult(mock->simulateWin());
        return;
    default:
        return;
    }

    sts::MockCase fixture;
    fixture.energy = mockEnergy_;
    fixture.block = (mockShield_ & 1) ? 5 : 0;
    fixture.persistentBlock = (mockShield_ & 2) ? 8 : 0;
    fixture.intent = intents[mockIntent_];
    fixture.presentationHand = true;
    mock->setCase(fixture);
    target_.reset();
    message_.clear();
    redraw();
}
