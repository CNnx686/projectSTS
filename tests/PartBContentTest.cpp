#include "content/CardLibrary.h"
#include "adapters/DefaultContentSource.h"
#include "adapters/BattleGameData.h"
#include "adapters/CoopBattleHost.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <algorithm>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using content::CardLibrary;

#define CHECK_TRUE(value) do { if (!(value)) { \
    std::cerr << "CHECK failed at line " << __LINE__ << ": " #value "\n"; \
    assert(value); \
} } while (false)

static std::string readText(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    std::string text(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    // Git may check JSON fixtures out with CRLF on Windows. Keep mutation
    // anchors platform-independent before applying exact JSON replacements.
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    return text;
}
static void writeText(const fs::path& path, const std::string& text) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << text;
}
static void replaceFirst(std::string& text, const std::string& from, const std::string& to) {
    const std::size_t at = text.find(from);
    CHECK_TRUE(at != std::string::npos);
    text.replace(at, from.size(), to);
}
static void replaceAll(std::string& text, const std::string& from, const std::string& to) {
    std::size_t at = text.find(from);
    CHECK_TRUE(at != std::string::npos);
    while (at != std::string::npos) {
        text.replace(at, from.size(), to);
        at = text.find(from, at + to.size());
    }
}
static void replaceAfter(std::string& text, const std::string& anchor,
                         const std::string& from, const std::string& to) {
    const std::size_t start = text.find(anchor);
    CHECK_TRUE(start != std::string::npos);
    const std::size_t at = text.find(from, start + anchor.size());
    CHECK_TRUE(at != std::string::npos);
    text.replace(at, from.size(), to);
}

struct TempContent {
    fs::path root;
    TempContent() { reset(); }
    ~TempContent() { std::error_code ec; fs::remove_all(root, ec); }
    void reset() {
        std::error_code ec;
        if (!root.empty()) fs::remove_all(root, ec);
        root = fs::temp_directory_path() /
            ("projectSTS-partB-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(root);
        for (const auto& entry : fs::directory_iterator("Resources")) {
            if (entry.path().extension() == ".json")
                fs::copy_file(entry.path(), root / entry.path().filename());
        }
    }
    fs::path file(const std::string& name) const { return root / name; }
};

static void load(CardLibrary& library, const std::string& directory) {
    std::string error;
    const bool ok = library.loadDirectory(directory, error);
    if (!ok) std::cerr << error << '\n';
    CHECK_TRUE(ok);
}
static void expectFailure(CardLibrary& library, const std::string& directory) {
    std::string error;
    CHECK_TRUE(!library.loadDirectory(directory, error));
    CHECK_TRUE(!error.empty());
    std::cout << "Expected rejection: " << error << '\n';
}
static void expectFailureContaining(CardLibrary& library, const std::string& directory,
                                    const std::string& needle) {
    std::string error;
    CHECK_TRUE(!library.loadDirectory(directory, error));
    CHECK_TRUE(!error.empty());
    CHECK_TRUE(error.find(needle) != std::string::npos);
    std::cout << "Expected rejection: " << error << '\n';
}

struct InvalidRuleEnemyFixture { int mode = 0; };
static bool loadInvalidRuleEnemy(const void* context, CoreEnemyKind kind, EnemySlot& slot) {
    if (kind != CoreEnemyKind::RockBeast) return false;
    const auto* fixture = static_cast<const InvalidRuleEnemyFixture*>(context);
    slot.unit = std::make_unique<Combatant>(20);
    CoreEnemyIntent attack;
    attack.kind = CoreIntentKind::Attack;
    attack.damage = 5;
    slot.pattern = {attack};
    if (fixture->mode == 0) {
        CoreEnemyIntent invalid = attack;
        invalid.damageMin = 8;
        invalid.damageMax = 3; // reversed range must never reach uniform_int_distribution
        slot.phaseTwoPattern = {invalid};
    } else if (fixture->mode == 1) {
        slot.maxRoars = 1;
        slot.roarFallback = attack;
        slot.roarFallback.damage = 1000001;
    } else if (fixture->mode == 2) {
        slot.maxHpMax = 10; // lower than the provider's base HP
    } else if (fixture->mode == 3) {
        slot.burrowAtPercent = 101;
    } else if (fixture->mode == 4) {
        slot.kind = CoreEnemyKind::Slime; // provider must not substitute another enemy identity
    } else if (fixture->mode == 5) {
        slot.pattern[0].status = static_cast<StatusType>(99);
    } else if (fixture->mode == 6) {
        slot.unit = std::make_unique<Combatant>(600000);
    }
    return true;
}

static void testRuleEnemyProviderValidation() {
    const RuleEnemyProvider previous = ruleEnemyProvider();
    InvalidRuleEnemyFixture fixture;
    ruleEnemyProvider().context = &fixture;
    ruleEnemyProvider().load = &loadInvalidRuleEnemy;
    for (int mode = 0; mode < 7; ++mode) {
        fixture.mode = mode;
        Battle battle(7);
        CHECK_TRUE(battle.addPlayer(30, {}));
        if (mode == 6) {
            CHECK_TRUE(battle.addPlayer(30, {}));
            CHECK_TRUE(!battle.addRuleEnemy(CoreEnemyKind::RockBeast, 0, true));
        } else {
            CHECK_TRUE(!battle.addRuleEnemy(CoreEnemyKind::RockBeast));
        }
    }
    ruleEnemyProvider() = previous;
    std::cout << "Custom rule-enemy providers reject invalid phase intents, fallback values, HP ranges, thresholds, identity, status enums and scaled HP PASS\n";
}

static Card damageCard(int amount) {
    Card card;
    card.id = "test_strike";
    card.name = card.id;
    card.cost = 0;
    card.type = CardType::Attack;
    card.target = TargetType::Enemy;
    card.effects.push_back({EffectKind::Damage, amount});
    return card;
}
static Card poisonCard(bool attack = false) {
    Card card;
    card.id = attack ? "poison_blade" : "corrode";
    card.name = card.id;
    card.cost = 0;
    card.type = attack ? CardType::Attack : CardType::Skill;
    card.target = TargetType::Enemy;
    if (attack) card.effects.push_back({EffectKind::Damage, 4});
    card.effects.push_back({EffectKind::Poison, 3});
    return card;
}
static void nextRound(Battle& battle) {
    while (battle.getPhase() == BattlePhase::PlayerTurn)
        CHECK_TRUE(battle.endTurn(battle.getCurrentPlayerIndex()) == PlayCardResult::Success);
    if (battle.getPhase() == BattlePhase::EnemyTurn) CHECK_TRUE(battle.resolveEnemyTurn());
}
static int handIndex(const Battle& battle, const std::string& id) {
    const auto& hand = battle.getPlayer(0).deck.getHand();
    for (int i = 0; i < static_cast<int>(hand.size()); ++i)
        if (hand[i].card.id == id) return i;
    return -1;
}
static void playById(Battle& battle, const std::string& id, int target = -1) {
    const int index = handIndex(battle, id);
    CHECK_TRUE(index >= 0);
    CHECK_TRUE(battle.playCard(0, index, target) == PlayCardResult::Success);
}
static void playByDamage(Battle& battle, int amount) {
    const auto& hand = battle.getPlayer(0).deck.getHand();
    for (int i = 0; i < static_cast<int>(hand.size()); ++i) {
        if (hand[i].card.effects[0].value == amount) {
            CHECK_TRUE(battle.playCard(0, i, 0) == PlayCardResult::Success);
            return;
        }
    }
    CHECK_TRUE(false);
}

static void testCombatantNumericSaturation() {
    Combatant unit(100);
    unit.addBlock((std::numeric_limits<int>::max)());
    unit.addBlock(1);
    CHECK_TRUE(unit.getBlock() == 1000000);

    unit.addPersistentBlock((std::numeric_limits<int>::max)());
    unit.addPersistentBlock(1);
    CHECK_TRUE(unit.getPersistentBlock() == 1000000);

    unit.addStatus(StatusType::Poison, (std::numeric_limits<int>::max)());
    unit.addStatus(StatusType::Poison, 1);
    CHECK_TRUE(unit.getStatus(StatusType::Poison) == 1000000);

    unit.addStatus(StatusType::Strength, (std::numeric_limits<int>::max)());
    unit.addStatus(StatusType::Strength, 1);
    CHECK_TRUE(unit.getStatus(StatusType::Strength) == 999997);
    unit.addStatus(StatusType::Strength, (std::numeric_limits<int>::min)());
    CHECK_TRUE(unit.getStatus(StatusType::Strength) == -3);
}

static void testBattleNumericSaturation() {
    // Extreme custom multipliers must not cause an out-of-range float-to-int cast.
    Combatant attacker(10);
    Combatant defender(10);
    CHECK_TRUE(Battle::calculateDamage((std::numeric_limits<int>::max)(),
        attacker, defender, 1.0) == (std::numeric_limits<int>::max)());
    CHECK_TRUE(Battle::calculateDamage((std::numeric_limits<int>::max)(),
        attacker, defender, 1.0e300) == (std::numeric_limits<int>::max)());
    CHECK_TRUE(Battle::calculateDamage(-100, attacker, defender, 1.0e300) == 0);
    CHECK_TRUE(Battle::calculateDamage(10, attacker, defender,
        std::numeric_limits<double>::quiet_NaN()) == 0);

    Card repeated = damageCard(0);
    repeated.effects[0].times = 101;
    CHECK_TRUE(!Battle::canResolveCard(repeated));
    repeated.effects[0].times = 100;
    CHECK_TRUE(Battle::canResolveCard(repeated));
    repeated.effects[0].value = 1000001;
    CHECK_TRUE(!Battle::canResolveCard(repeated));
    repeated.effects[0].value = 1000000;
    CHECK_TRUE(Battle::canResolveCard(repeated));
    repeated.cost = 1000001;
    CHECK_TRUE(!Battle::canResolveCard(repeated));
    Card ignoredDamageStatus = damageCard(5);
    ignoredDamageStatus.effects[0].status = StatusType::Weak;
    CHECK_TRUE(!Battle::canResolveCard(ignoredDamageStatus));
    Card ignoredBlockTimes;
    ignoredBlockTimes.id = "ignored_block_times";
    ignoredBlockTimes.name = ignoredBlockTimes.id;
    ignoredBlockTimes.type = CardType::Skill;
    ignoredBlockTimes.target = TargetType::Self;
    ignoredBlockTimes.effects.push_back({EffectKind::Block, 5});
    ignoredBlockTimes.effects[0].times = 2;
    CHECK_TRUE(!Battle::canResolveCard(ignoredBlockTimes));
    Card ignoredDrawPower;
    ignoredDrawPower.id = "ignored_draw_power";
    ignoredDrawPower.name = ignoredDrawPower.id;
    ignoredDrawPower.type = CardType::Skill;
    ignoredDrawPower.target = TargetType::None;
    ignoredDrawPower.effects.push_back({EffectKind::Draw, 1});
    ignoredDrawPower.effects[0].powerId = "metallicize";
    CHECK_TRUE(!Battle::canResolveCard(ignoredDrawPower));

    Card tooManyEffects = damageCard(0);
    tooManyEffects.effects.resize(33);
    CHECK_TRUE(!Battle::canResolveCard(tooManyEffects));

    // Enemy multi-hit intents are capped to prevent unbounded per-turn work.
    Battle hpBounds(1);
    CHECK_TRUE(!hpBounds.addPlayer(1000001, std::vector<Card>{}));
    CHECK_TRUE(hpBounds.addPlayer(1000000, std::vector<Card>{}));
    CHECK_TRUE(!hpBounds.addEnemy(std::make_unique<Combatant>(1000001),
        {[] { CoreEnemyIntent i; i.kind = CoreIntentKind::Attack; i.damage = 1; return i; }()}));

    Battle deckLimit(2);
    CHECK_TRUE(!deckLimit.addPlayer(80, std::vector<Card>(129, damageCard(0))));
    Battle enemyLimit(3);
    CHECK_TRUE(enemyLimit.addPlayer(80, {}));
    for (int i = 0; i < 4; ++i)
        CHECK_TRUE(enemyLimit.addEnemy(std::make_unique<Combatant>(10)));
    CHECK_TRUE(!enemyLimit.addEnemy(std::make_unique<Combatant>(10)));

    Battle intentBattle(1);
    CHECK_TRUE(intentBattle.addPlayer(10, std::vector<Card>{}));
    CoreEnemyIntent excessiveHits;
    excessiveHits.kind = CoreIntentKind::Attack;
    excessiveHits.damage = 1;
    excessiveHits.hits = 101;
    CHECK_TRUE(!intentBattle.addEnemy(std::make_unique<Combatant>(10), {excessiveHits}));

    BattlePlayer player(10, std::vector<Card>{}, 1);
    CHECK_TRUE(player.gainEnergy((std::numeric_limits<int>::max)()) == 1000000);
    CHECK_TRUE(player.getEnergy() == 1000000);
    CHECK_TRUE(player.gainEnergy(1) == 0);
    CHECK_TRUE(player.getEnergy() == 1000000);
}

static void testOfficialCatalog() {
    CardLibrary library;
    load(library, "Resources");
    CHECK_TRUE(library.cards().size() == 20);
    CHECK_TRUE(library.variants().size() == 1);
    CHECK_TRUE(library.characters().size() == 2);
    CHECK_TRUE(library.enemies().size() == 4);
    CHECK_TRUE(library.relics().size() == 5);

    std::set<EffectKind> kinds;
    int zeroCost = 0;
    for (const auto& definition : library.cards()) {
        if (definition.card.cost == 0) ++zeroCost;
        for (const auto& effect : definition.card.effects) kinds.insert(effect.kind);
    }
    CHECK_TRUE(zeroCost >= 2);
    CHECK_TRUE(kinds.size() >= 8);
    CHECK_TRUE(kinds.count(EffectKind::Damage));
    CHECK_TRUE(kinds.count(EffectKind::Block));
    CHECK_TRUE(kinds.count(EffectKind::Poison));
    CHECK_TRUE(kinds.count(EffectKind::Draw));
    CHECK_TRUE(kinds.count(EffectKind::ApplyStatus));
    CHECK_TRUE(kinds.count(EffectKind::AddPower));
    CHECK_TRUE(kinds.count(EffectKind::DamageRandom));
    CHECK_TRUE(kinds.count(EffectKind::ExecuteDamage));
    CHECK_TRUE(library.findCard("lainly_defend")->card.effects[0].value == 4);

    const auto* hayek = library.findCharacter("hayek");
    const auto* lainly = library.findCharacter("lainly");
    CHECK_TRUE(hayek && hayek->maxHp == 80 && hayek->initialDeck.size() == 10);
    CHECK_TRUE(hayek->chainChance == 0.0 && hayek->maxChain == 0);
    CHECK_TRUE(lainly && lainly->maxHp == 65 && lainly->initialDeck.size() == 9);
    CHECK_TRUE(lainly->chainChance == 0.6 && lainly->maxChain == 3);
    CHECK_TRUE(library.findEnemy("rock_beast")->pattern.size() == 2);
    CHECK_TRUE(library.findEnemy("skeleton_mage")->pattern.size() == 4);
    CHECK_TRUE(library.findEnemy("slime")->pattern.size() == 5);
    CHECK_TRUE(library.findEnemy("gatekeeper")->phaseTwoPattern.size() == 6);
    CHECK_TRUE(library.findRelic("iron_wall")->value == 6);
    CHECK_TRUE(library.findRelic("poison_coating")->value == 1);
    CHECK_TRUE(library.findRelic("embers")->value == 2);
    CHECK_TRUE(hayek->rewardExclusions.size() == 1 && hayek->rewardExclusions[0] == "lainly_defend");
    CHECK_TRUE(lainly->rewardExclusions.size() == 2);
    std::cout << "Official catalog counts, variant, references and eight effect kinds PASS\n";
}

static void testRewardPoolDataDriven() {
    auto source = sts::makeDefaultContentSource();
    const auto hayek = source->rewardPools("hayek");
    const auto lainly = source->rewardPools("lainly");
    const auto contains = [](const std::vector<std::string>& list, const std::string& id) {
        return std::find(list.begin(), list.end(), id) != list.end();
    };
    // Hayek excludes the gambler-only defend variant.
    CHECK_TRUE(!contains(hayek.common, "lainly_defend"));
    // Lainly excludes strike and defend from the common pool.
    CHECK_TRUE(!contains(lainly.common, "strike"));
    CHECK_TRUE(!contains(lainly.common, "defend"));
    // Character-exclusive cards go to their own exclusive pool.
    CHECK_TRUE(contains(hayek.exclusive, "execute"));
    CHECK_TRUE(contains(lainly.exclusive, "all_in"));
    CHECK_TRUE(!contains(hayek.common, "execute"));
    std::cout << "Reward pool exclusions come from character JSON PASS\n";
}

static void testSharedEnemyIntentContract() {
    const auto accepted = [](const CoreEnemyIntent& intent) {
        CHECK_TRUE(Battle::isValidEnemyIntent(intent));
    };
    const auto rejected = [](const CoreEnemyIntent& intent) {
        CHECK_TRUE(!Battle::isValidEnemyIntent(intent));
    };

    CoreEnemyIntent intent;
    intent.kind = CoreIntentKind::Attack; intent.damage = 8;
    accepted(intent);
    intent.status = StatusType::Vulnerable; intent.stacks = 2;
    accepted(intent);
    intent.block = 1;
    rejected(intent);

    intent = CoreEnemyIntent{}; intent.kind = CoreIntentKind::Defend; intent.block = 5;
    accepted(intent);
    intent.damage = 1;
    rejected(intent);

    intent = CoreEnemyIntent{}; intent.kind = CoreIntentKind::Buff;
    intent.status = StatusType::Strength; intent.stacks = 2;
    accepted(intent);
    intent.status = StatusType::Weak;
    rejected(intent);

    intent = CoreEnemyIntent{}; intent.kind = CoreIntentKind::Debuff;
    intent.status = StatusType::Strength; intent.stacks = -2;
    intent.stacksMin = -2; intent.stacksMax = -1;
    accepted(intent);
    intent.stacks = 1; intent.stacksMin = -1; intent.stacksMax = -1;
    rejected(intent);

    intent = CoreEnemyIntent{}; intent.kind = CoreIntentKind::Debuff;
    intent.shieldLoss = 6;
    accepted(intent);

    intent = CoreEnemyIntent{}; intent.kind = CoreIntentKind::Burrow; intent.block = 8;
    accepted(intent);
    intent.stacks = 1;
    rejected(intent);

    intent = CoreEnemyIntent{}; intent.kind = CoreIntentKind::Stunned;
    accepted(intent);
    intent.block = 1;
    rejected(intent);

    intent = CoreEnemyIntent{}; intent.kind = CoreIntentKind::Unknown;
    accepted(intent);
    intent.damage = 1;
    rejected(intent);

    intent = CoreEnemyIntent{}; intent.kind = CoreIntentKind::Attack;
    intent.damage = 8; intent.status = StatusType::Vulnerable;
    intent.stacks = 0; intent.stacksMin = 0; intent.stacksMax = 2;
    accepted(intent);
    intent.status = StatusType::Strength;
    rejected(intent);

    // The production JSON catalog must pass the same validator all the way
    // through provider loading and Battle::startBattle for every built-in enemy.
    CardLibrary library;
    load(library, "Resources");
    library.activate();
    const CoreEnemyKind kinds[] = {
        CoreEnemyKind::Slime, CoreEnemyKind::SkeletonMage,
        CoreEnemyKind::RockBeast, CoreEnemyKind::Gatekeeper
    };
    for (CoreEnemyKind kind : kinds) {
        Battle battle(91);
        CHECK_TRUE(battle.addPlayer(500, {}));
        CHECK_TRUE(battle.addRuleEnemy(kind));
        CHECK_TRUE(battle.startBattle());
    }
    std::cout << "Shared enemy intent contract and all built-in rule enemies PASS\n";
}

static void testEnemyJsonExecution() {
    {
        // Poison is a supported enemy status in the core contract and must be
        // accepted consistently by the JSON schema, loader and battle runtime.
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"id\": \"skeleton_mage\"",
                     "\"stacks\": -2, \"status\": \"strength\"",
                     "\"stacks\": 2, \"status\": \"poison\"");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        load(library, temp.root.string());
        library.activate();
        Battle battle(12);
        CHECK_TRUE(battle.addPlayer(100, {}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::SkeletonMage));
        CHECK_TRUE(battle.startBattle());
        CHECK_TRUE(battle.getEnemyIntent(0)->status == StatusType::Poison);
        CHECK_TRUE(battle.getEnemyIntent(0)->stacks == 2);
        nextRound(battle);
        CHECK_TRUE(battle.getPlayer(0).unit.getStatus(StatusType::Poison) == 2);
    }
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        // Keep the base damage inside the updated fixed interval so this
        // remains a valid positive fixture under semantic range validation.
        replaceAfter(json, "\"id\": \"rock_beast\"", "\"damage\": 9", "\"damage\": 21");
        replaceAfter(json, "\"id\": \"rock_beast\"", "\"damageMin\": 9", "\"damageMin\": 21");
        replaceAfter(json, "\"id\": \"rock_beast\"", "\"damageMax\": 13", "\"damageMax\": 21");
        writeText(temp.file("enemies.json"), json);
        CardLibrary changed;
        load(changed, temp.root.string());
        changed.activate();
        Battle battle(1);
        CHECK_TRUE(battle.addPlayer(500, {}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::RockBeast));
        CHECK_TRUE(battle.startBattle());
        CHECK_TRUE(battle.getEnemyIntent(0)->damage == 21);
        std::cout << "Changed JSON range drives the real next-intent value PASS\n";
    }
    {
        CardLibrary library;
        load(library, "Resources");
        library.activate();
        Battle battle(4);
        CHECK_TRUE(battle.addPlayer(500, {}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::Slime));
        CHECK_TRUE(battle.startBattle());
        const CoreIntentKind expected[] = {
            CoreIntentKind::Attack, CoreIntentKind::Attack, CoreIntentKind::Defend,
            CoreIntentKind::Attack, CoreIntentKind::Debuff
        };
        for (int i = 0; i < 5; ++i) {
            CHECK_TRUE(battle.getEnemyIntent(0)->kind == expected[i]);
            nextRound(battle);
        }
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Attack);
        std::cout << "JSON pattern cycles and refreshes after every action PASS\n";
    }
    {
        CardLibrary library;
        load(library, "Resources");
        library.activate();
        Battle battle(1);
        CHECK_TRUE(battle.addPlayer(500, {damageCard(27), damageCard(1)}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::RockBeast));
        CHECK_TRUE(battle.startBattle());
        playByDamage(battle, 27);
        playByDamage(battle, 1);
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Burrow);
        nextRound(battle);
        CHECK_TRUE(battle.getEnemy(0).getPersistentBlock() == 8);
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Attack);
        std::cout << "Rock beast JSON burrow threshold, shield and insertion PASS\n";
    }
    {
        CardLibrary library;
        load(library, "Resources");
        library.activate();
        Battle battle(3);
        CHECK_TRUE(battle.addPlayer(500, {damageCard(59), damageCard(1)}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::Gatekeeper));
        CHECK_TRUE(battle.startBattle());
        playByDamage(battle, 59);
        playByDamage(battle, 1);
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Stunned);
        nextRound(battle);
        CHECK_TRUE(battle.getPlayer(0).unit.getHp() == 500);
        CHECK_TRUE(battle.getEnemyIntent(0)->damage == 10);
        nextRound(battle);
        CHECK_TRUE(battle.getEnemyIntent(0)->damage == 18);
        CHECK_TRUE(battle.getEnemyIntent(0)->stacks == 2);
        std::cout << "Boss JSON half-HP stun and phase-two pattern PASS\n";
    }
}

static void testRelicJsonExecution() {
    CardLibrary library;
    load(library, "Resources");
    library.activate();
    {
        Battle battle;
        CHECK_TRUE(battle.addPlayer(80, {poisonCard()}));
        CHECK_TRUE(battle.addRelic(0, "relic_poison"));
        CHECK_TRUE(dynamic_cast<DataRelic*>(battle.getPlayer(0).relics[0].get()) != nullptr);
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(40)));
        CHECK_TRUE(battle.startBattle());
        playById(battle, "corrode", 0);
        CHECK_TRUE(battle.getEnemy(0).getStatus(StatusType::Poison) == 4);
    }
    {
        Battle battle;
        CHECK_TRUE(battle.addPlayer(80, {}));
        CHECK_TRUE(battle.addRelic(0, "relic_ember"));
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(10)));
        CHECK_TRUE(battle.startBattle());
        CHECK_TRUE(battle.endTurn(0) == PlayCardResult::Success);
        CHECK_TRUE(battle.getEnemy(0).getHp() == 8);
    }
    {
        Battle battle(42);
        CHECK_TRUE(battle.addPlayer(80, {}));
        CHECK_TRUE(battle.addRelic(0, "star_poker"));
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(40)));
        CHECK_TRUE(battle.startBattle());
        CHECK_TRUE(battle.getPlayer(0).getEnergy() >= 3 && battle.getPlayer(0).getEnergy() <= 5);
    }
    {
        Battle battle;
        CHECK_TRUE(battle.addPlayer(80, {damageCard(6), damageCard(6)}));
        CHECK_TRUE(battle.addRelic(0, "veteran_gloves"));
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(battle.startBattle());
        playByDamage(battle, 6);
        CHECK_TRUE(battle.getEnemy(0).getHp() == 88);
        playByDamage(battle, 6);
        CHECK_TRUE(battle.getEnemy(0).getHp() == 82);
    }
    {
        Battle battle;
        CHECK_TRUE(battle.addPlayer(80, {poisonCard(true)}));
        CHECK_TRUE(battle.addRelic(0, "veteran_gloves"));
        CHECK_TRUE(battle.addRelic(0, "relic_poison"));
        CHECK_TRUE(battle.addRelic(0, "relic_iron_wall"));
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(battle.startBattle());
        CHECK_TRUE(battle.getPlayer(0).unit.getBlock() == 0); // v1.28 first-turn clear
        playById(battle, "poison_blade", 0);
        CHECK_TRUE(battle.getEnemy(0).getHp() == 92);
        CHECK_TRUE(battle.getEnemy(0).getStatus(StatusType::Poison) == 4);
        int glove = -1, venom = -1, sequence = 0;
        for (const auto& event : battle.getEventLog().entries()) {
            if (event.kind != CoreEventKind::RelicTriggered) continue;
            if (event.detail == "veteran_gloves x2.000000") glove = sequence;
            if (event.detail == "relic_poison") venom = sequence;
            ++sequence;
        }
        CHECK_TRUE(glove >= 0 && venom > glove);
    }
    std::cout << "Five JSON relics, aliases, ordering and poison/glove interaction PASS\n";
}

static void testCardEffectExecution() {
    CardLibrary library;
    load(library, "Resources");
    library.activate();
    const auto card = [&](const char* id) { return library.findCard(id)->card; };
    {
        Battle b;
        CHECK_TRUE(b.addPlayer(80, {card("strike")}));
        CHECK_TRUE(b.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(b.startBattle());
        playById(b, "strike", 0);
        CHECK_TRUE(b.getEnemy(0).getHp() == 94);
    }
    {
        Battle b;
        CHECK_TRUE(b.addPlayer(80, {card("defend")}));
        CHECK_TRUE(b.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(b.startBattle());
        playById(b, "defend");
        CHECK_TRUE(b.getPlayer(0).unit.getBlock() == 5);
    }
    {
        Battle b;
        CHECK_TRUE(b.addPlayer(80, {card("corrode")}));
        CHECK_TRUE(b.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(b.startBattle());
        playById(b, "corrode", 0);
        CHECK_TRUE(b.getEnemy(0).getStatus(StatusType::Poison) == 4);
    }
    {
        Battle b;
        CHECK_TRUE(b.addPlayer(80, std::vector<Card>(8, card("insight"))));
        CHECK_TRUE(b.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(b.startBattle());
        playById(b, "insight");
        CHECK_TRUE(b.getPlayer(0).deck.getHandCount() == 6);
    }
    {
        Battle b;
        CHECK_TRUE(b.addPlayer(80, {card("battle_spirit")}));
        CHECK_TRUE(b.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(b.startBattle());
        playById(b, "battle_spirit");
        CHECK_TRUE(b.getPlayer(0).unit.getStatus(StatusType::Strength) == 1);
    }
    {
        Battle b;
        CHECK_TRUE(b.addPlayer(80, {card("metallicize")}));
        CHECK_TRUE(b.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(b.startBattle());
        playById(b, "metallicize");
        CHECK_TRUE(b.getPlayer(0).powers.size() == 1);
        CHECK_TRUE(b.getPlayer(0).deck.getExhaustPileCount() == 1);
        CHECK_TRUE(b.endTurn(0) == PlayCardResult::Success);
        CHECK_TRUE(b.getPlayer(0).unit.getBlock() == 3);
    }
    {
        Battle b(7);
        CHECK_TRUE(b.addPlayer(80, {card("light_strike")}));
        CHECK_TRUE(b.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(b.startBattle());
        playById(b, "light_strike", 0);
        CHECK_TRUE(b.getEnemy(0).getHp() >= 96 && b.getEnemy(0).getHp() <= 98);
    }
    {
        Battle b;
        CHECK_TRUE(b.addPlayer(80, {card("execute")}));
        CHECK_TRUE(b.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(b.startBattle());
        playById(b, "execute", 0);
        CHECK_TRUE(b.getEnemy(0).getHp() == 76);
        Battle low;
        CHECK_TRUE(low.addPlayer(80, {card("execute")}));
        CHECK_TRUE(low.addEnemy(std::make_unique<Combatant>(20)));
        CHECK_TRUE(low.startBattle());
        playById(low, "execute", 0);
        CHECK_TRUE(low.getPhase() == BattlePhase::Victory);
    }
    {
        Battle b;
        CHECK_TRUE(b.addPlayer(80, {card("battle_spirit"), card("break_guard"),
                                    card("light_strike"), card("heavy_slash")}));
        CHECK_TRUE(b.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(b.startBattle());
        playById(b, "battle_spirit");
        playById(b, "break_guard", 0);
        playById(b, "light_strike", 0);
        CHECK_TRUE(b.getPlayer(0).getEnergy() == 3);
        playById(b, "heavy_slash", 0);
        CHECK_TRUE(b.getPlayer(0).getEnergy() == 1);
    }
    {
        Card expensive = card("strike");
        expensive.cost = 4;
        Battle b;
        CHECK_TRUE(b.addPlayer(80, {expensive}));
        CHECK_TRUE(b.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(b.startBattle());
        CHECK_TRUE(b.playCard(0, 0, 0) == PlayCardResult::NotEnoughEnergy);
        CHECK_TRUE(b.getPlayer(0).getEnergy() == 3);
        CHECK_TRUE(b.getPlayer(0).deck.getHandCount() == 1);
        CHECK_TRUE(b.getPlayer(0).deck.getDiscardPileCount() == 0);
    }
    std::cout << "Eight effect kinds, zero-cost, power exhaust and energy rejection PASS\n";
}

static void testDefaultSourceSentinel() {
    TempContent temp;
    std::string json = readText(temp.file("cards.json"));
    replaceFirst(json, "\"kind\": \"damage\", \"value\": 6",
                 "\"kind\": \"damage\", \"value\": 23");
    writeText(temp.file("cards.json"), json);
    auto source = sts::makeContentSource(temp.root.string());
    sts::BattleGameData data(source);
    const auto roster = data.characters();
    CHECK_TRUE(roster.size() == 2);
    sts::BattleInput input;
    input.battleId = 1;
    input.kind = sts::NodeKind::Boss;
    input.seed = 7;
    input.character = roster[0];
    input.hp = 80;
    input.deck = {"strike"};
    CHECK_TRUE(data.beginBattle(input).code == sts::Error::Ok);
    auto view = data.battleView();
    CHECK_TRUE(view.hand.size() == 1 && view.enemies.size() == 1);
    CHECK_TRUE(view.enemies[0].hp == 120);
    CHECK_TRUE(data.playCard(1, 1, view.hand[0].instance, 1).code == sts::Error::Ok);
    view = data.battleView();
    CHECK_TRUE(view.enemies[0].hp == 97);
    CHECK_TRUE(view.revision == 2);
    std::cout << "DefaultContentSource JSON sentinel reaches real GameData battle PASS\n";

    // The production encounter path must preserve the JSON 17-18 HP range.
    bool sawSlime = false;
    for (unsigned seed = 0; seed < 32; ++seed) {
        auto rangedSource = sts::makeContentSource("Resources");
        sts::BattleGameData rangedGame(rangedSource);
        const auto rangedRoster = rangedGame.characters();
        sts::BattleInput rangedInput;
        rangedInput.battleId = 100 + seed;
        rangedInput.kind = sts::NodeKind::Fight;
        rangedInput.nodeId = 1;
        rangedInput.seed = seed;
        rangedInput.character = rangedRoster[0];
        rangedInput.hp = rangedRoster[0].maxHp;
        rangedInput.deck = {"strike"};
        CHECK_TRUE(rangedGame.beginBattle(rangedInput).code == sts::Error::Ok);
        const auto rangedView = rangedGame.battleView();
        for (const auto& enemy : rangedView.enemies) {
            if (enemy.name != "史莱姆") continue;
            CHECK_TRUE(enemy.maxHp >= 17 && enemy.maxHp <= 18);
            sawSlime = true;
        }
    }
    CHECK_TRUE(sawSlime);
    std::cout << "Production GameData preserves seeded JSON slime HP range 17-18 PASS\n";

    // The two-player host must use the same production encounter catalog and
    // preserve the JSON HP range after the documented 1.8x co-op scaling.
    bool sawCoopSlime = false;
    for (unsigned seed = 0; seed < 32; ++seed) {
        sts::CoopBattleHost host(sts::makeDefaultContentSource());
        sts::CoopBattleInput coopInput;
        coopInput.battleId = 200 + seed;
        coopInput.nodeId = 1;
        coopInput.kind = sts::NodeKind::Fight;
        coopInput.characterIds = {"hayek", "hayek"};
        coopInput.seed = seed;
        CHECK_TRUE(host.beginBattle(coopInput).code == sts::Error::Ok);
        const auto coopView = host.snapshot();
        CHECK_TRUE(coopView.enemies.size() == 1 || coopView.enemies.size() == 2);
        for (const auto& enemy : coopView.enemies) {
            if (enemy.name != "史莱姆") continue;
            CHECK_TRUE(enemy.maxHp == 31 || enemy.maxHp == 33);
            CHECK_TRUE(enemy.intent.has_value());
            CHECK_TRUE(enemy.intent->damage == 3 && enemy.intent->hits == 2);
            sawCoopSlime = true;
        }
    }
    CHECK_TRUE(sawCoopSlime);
    std::cout << "Production co-op host preserves JSON slime HP range after 1.8x scaling PASS\n";
}

static void testDataDrivenSentinels() {
    // A: changing the JSON pattern order changes the executed enemy sequence.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceFirst(json, "{ \"type\": \"attack\", \"damage\": 3, \"hits\": 2 }",
                     "{ \"type\": \"defend\", \"block\": 4 }");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        load(library, temp.root.string());
        library.activate();
        Battle battle(4);
        CHECK_TRUE(battle.addPlayer(500, {}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::Slime));
        CHECK_TRUE(battle.startBattle());
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Defend);
        CHECK_TRUE(battle.getEnemyIntent(0)->block == 4);
        nextRound(battle);
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Attack);
        CHECK_TRUE(battle.getEnemyIntent(0)->damage == 3);
        std::cout << "A changed pattern order drives executed intents PASS\n";
    }
    // B: changing an enemy action parameter changes the real damage dealt.
    {
        CardLibrary official;
        load(official, "Resources");
        official.activate();
        Battle before(11);
        CHECK_TRUE(before.addPlayer(500, {}));
        CHECK_TRUE(before.addRuleEnemy(CoreEnemyKind::SkeletonMage));
        CHECK_TRUE(before.startBattle());
        nextRound(before);
        nextRound(before);
        CHECK_TRUE(before.getPlayer(0).unit.getHp() == 492);
        official.deactivate();

        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"id\": \"skeleton_mage\"", "\"damage\": 8", "\"damage\": 15");
        writeText(temp.file("enemies.json"), json);
        CardLibrary changed;
        load(changed, temp.root.string());
        changed.activate();
        Battle after(11);
        CHECK_TRUE(after.addPlayer(500, {}));
        CHECK_TRUE(after.addRuleEnemy(CoreEnemyKind::SkeletonMage));
        CHECK_TRUE(after.startBattle());
        nextRound(after);
        nextRound(after);
        CHECK_TRUE(after.getPlayer(0).unit.getHp() == 485);
        std::cout << "B changed enemy damage 8->15 changes dealt HP 492->485 PASS\n";
    }
    // C: changing one relic parameter changes its result; the other relic is unchanged.
    {
        CardLibrary official;
        load(official, "Resources");
        official.activate();
        Battle before;
        CHECK_TRUE(before.addPlayer(80, {poisonCard()}));
        CHECK_TRUE(before.addRelic(0, "relic_ember"));
        CHECK_TRUE(before.addRelic(0, "relic_poison"));
        CHECK_TRUE(before.addEnemy(std::make_unique<Combatant>(40)));
        CHECK_TRUE(before.startBattle());
        playById(before, "corrode", 0);
        CHECK_TRUE(before.getEnemy(0).getStatus(StatusType::Poison) == 4);
        CHECK_TRUE(before.endTurn(0) == PlayCardResult::Success);
        CHECK_TRUE(before.getEnemy(0).getHp() == 38);
        official.deactivate();

        TempContent temp;
        std::string json = readText(temp.file("relics.json"));
        replaceFirst(json, "{ \"type\": \"damage_all\", \"value\": 2 }",
                     "{ \"type\": \"damage_all\", \"value\": 5 }");
        writeText(temp.file("relics.json"), json);
        CardLibrary changed;
        load(changed, temp.root.string());
        changed.activate();
        Battle after;
        CHECK_TRUE(after.addPlayer(80, {poisonCard()}));
        CHECK_TRUE(after.addRelic(0, "relic_ember"));
        CHECK_TRUE(after.addRelic(0, "relic_poison"));
        CHECK_TRUE(after.addEnemy(std::make_unique<Combatant>(40)));
        CHECK_TRUE(after.startBattle());
        playById(after, "corrode", 0);
        CHECK_TRUE(after.getEnemy(0).getStatus(StatusType::Poison) == 4); // unchanged relic
        CHECK_TRUE(after.endTurn(0) == PlayCardResult::Success);
        CHECK_TRUE(after.getEnemy(0).getHp() == 35); // ember 2 -> 5
        std::cout << "C changed ember 2->5 changes enemy HP 38->35, poison relic unchanged PASS\n";
    }
    // D: changing a relic trigger moves the effect to the new timing.
    {
        TempContent temp;
        std::string json = readText(temp.file("relics.json"));
        replaceFirst(json,
            "\"trigger\": \"card_played\",\n      \"effect\": { \"type\": \"poison_bonus\", \"value\": 1 },",
            "\"trigger\": \"turn_end\",\n      \"effect\": { \"type\": \"damage_all\", \"value\": 3 },");
        writeText(temp.file("relics.json"), json);
        CardLibrary changed;
        load(changed, temp.root.string());
        changed.activate();
        Battle battle;
        CHECK_TRUE(battle.addPlayer(80, {poisonCard()}));
        CHECK_TRUE(battle.addRelic(0, "relic_poison"));
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(40)));
        CHECK_TRUE(battle.startBattle());
        playById(battle, "corrode", 0);
        CHECK_TRUE(battle.getEnemy(0).getStatus(StatusType::Poison) == 3); // bonus no longer fires
        CHECK_TRUE(battle.endTurn(0) == PlayCardResult::Success);
        CHECK_TRUE(battle.getEnemy(0).getHp() == 37); // new turn_end effect fires
        std::cout << "D changed relic trigger stops card bonus and fires at turn end PASS\n";
    }
    // E: changing a card parameter changes the real battle result.
    {
        CardLibrary official;
        load(official, "Resources");
        official.activate();
        Battle before;
        CHECK_TRUE(before.addPlayer(80, {official.findCard("defend")->card}));
        CHECK_TRUE(before.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(before.startBattle());
        playById(before, "defend");
        CHECK_TRUE(before.getPlayer(0).unit.getBlock() == 5);
        official.deactivate();

        TempContent temp;
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"kind\": \"block\", \"value\": 5",
                     "\"kind\": \"block\", \"value\": 9");
        writeText(temp.file("cards.json"), json);
        CardLibrary changed;
        load(changed, temp.root.string());
        changed.activate();
        Battle after;
        CHECK_TRUE(after.addPlayer(80, {changed.findCard("defend")->card}));
        CHECK_TRUE(after.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(after.startBattle());
        playById(after, "defend");
        CHECK_TRUE(after.getPlayer(0).unit.getBlock() == 9);
        std::cout << "E changed card block 5->9 changes real shield PASS\n";
    }
    // F: changing the character deck changes the deck used by the real battle.
    {
        TempContent temp;
        std::string json = readText(temp.file("characters.json"));
        replaceAll(json, "\"strike\"", "\"insight\"");
        replaceAll(json, "\"defend\"", "\"insight\"");
        replaceAll(json, "\"battle_spirit\"", "\"insight\"");
        replaceAll(json, "\"break_guard\"", "\"insight\"");
        replaceAll(json, "\"heavy_slash\"", "\"insight\"");
        writeText(temp.file("characters.json"), json);
        auto source = sts::makeContentSource(temp.root.string());
        sts::BattleGameData data(source);
        const auto roster = data.characters();
        CHECK_TRUE(roster[0].deck.size() == 10);
        int insights = 0;
        for (const auto& id : roster[0].deck) if (id == "insight") ++insights;
        CHECK_TRUE(insights == 10);
        sts::BattleInput input;
        input.battleId = 1;
        input.kind = sts::NodeKind::Boss;
        input.seed = 7;
        input.character = roster[0];
        input.hp = 80;
        input.deck = roster[0].deck;
        CHECK_TRUE(data.beginBattle(input).code == sts::Error::Ok);
        const auto view = data.battleView();
        CHECK_TRUE(view.hand.size() == 5);
        for (const auto& card : view.hand) CHECK_TRUE(card.card == "insight");
        std::cout << "F changed character deck (10 insight) reaches real battle hand PASS\n";
    }
}

static void testSpecialThresholdSentinels() {
    // Burrow threshold moved from 30% to 80% changes the real trigger point.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"id\": \"rock_beast\"", "\"hpPercent\": 30", "\"hpPercent\": 80");
        writeText(temp.file("enemies.json"), json);
        CardLibrary changed;
        load(changed, temp.root.string());
        changed.activate();
        Battle battle(1);
        CHECK_TRUE(battle.addPlayer(500, {damageCard(9)}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::RockBeast));
        CHECK_TRUE(battle.startBattle());
        playByDamage(battle, 9);
        CHECK_TRUE(battle.getEnemy(0).getHp() == 31);
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Burrow);
        const int hp = battle.getPlayer(0).unit.getHp();
        nextRound(battle);
        CHECK_TRUE(battle.getPlayer(0).unit.getHp() == hp); // burrowed turn does not attack
        CHECK_TRUE(battle.getEnemy(0).getPersistentBlock() == 8);
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Attack);
        std::cout << "Burrow threshold 30->80 triggers at HP 31 and skips the attack PASS\n";
    }
    // Stun threshold moved from 50% to 25%, and phase two comes from JSON.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"id\": \"gatekeeper\"", "\"hpPercent\": 50", "\"hpPercent\": 25");
        replaceAfter(json, "\"phaseTwoPattern\"", "{ \"type\": \"attack\", \"damage\": 10 }",
                     "{ \"type\": \"attack\", \"damage\": 14 }");
        writeText(temp.file("enemies.json"), json);
        CardLibrary changed;
        load(changed, temp.root.string());
        changed.activate();
        Battle battle(3);
        CHECK_TRUE(battle.addPlayer(500, {damageCard(59), damageCard(31)}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::Gatekeeper));
        CHECK_TRUE(battle.startBattle());
        playByDamage(battle, 59);
        CHECK_TRUE(battle.getEnemy(0).getHp() == 61);
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Attack); // 61 > 30
        playByDamage(battle, 31);
        CHECK_TRUE(battle.getEnemy(0).getHp() == 30);
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Stunned);
        nextRound(battle);
        CHECK_TRUE(battle.getPlayer(0).unit.getHp() == 500);
        CHECK_TRUE(battle.getEnemyIntent(0)->damage == 14); // JSON phase two
        nextRound(battle);
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Attack);
        CHECK_TRUE(battle.getEnemyIntent(0)->stacks == 2); // heavy strike follows
        std::cout << "Stun threshold 50->25 and JSON phase-two pattern PASS\n";
    }
}

static void testProviderScoping() {
    const auto previousRelic = relicDefinitionProvider();
    const auto previousEnemy = ruleEnemyProvider();
    {
        CardLibrary library;
        load(library, "Resources");
        library.activate();
        CHECK_TRUE(relicDefinitionProvider().find != nullptr);
        CHECK_TRUE(ruleEnemyProvider().load != nullptr);
        std::unique_ptr<Relic> relic = makeRelic("embers");
        CHECK_TRUE(relic && dynamic_cast<DataRelic*>(relic.get()) != nullptr);
        CHECK_TRUE(relic->id() == "relic_ember");
    }
    // A temporary catalog must restore the provider that was active before it.
    CHECK_TRUE(relicDefinitionProvider().context == previousRelic.context);
    CHECK_TRUE(relicDefinitionProvider().find == previousRelic.find);
    CHECK_TRUE(ruleEnemyProvider().context == previousEnemy.context);
    CHECK_TRUE(ruleEnemyProvider().load == previousEnemy.load);
    std::unique_ptr<Relic> restored = makeRelic("relic_ember");
    CHECK_TRUE(restored != nullptr);
    if (previousRelic.find)
        CHECK_TRUE(dynamic_cast<DataRelic*>(restored.get()) != nullptr);
    else
        CHECK_TRUE(dynamic_cast<EmberRelic*>(restored.get()) != nullptr);

    // Older catalogs may be destroyed while a newer catalog remains active.
    // The newer catalog must stay installed, and its destruction must restore
    // the original provider rather than the already-destroyed older catalog.
    {
        auto older = std::unique_ptr<CardLibrary>(new CardLibrary());
        auto newer = std::unique_ptr<CardLibrary>(new CardLibrary());
        load(*older, "Resources");
        load(*newer, "Resources");
        older->activate();
        newer->activate();
        CHECK_TRUE(relicDefinitionProvider().context == newer.get());
        CHECK_TRUE(ruleEnemyProvider().context == newer.get());
        older.reset();
        CHECK_TRUE(relicDefinitionProvider().context == newer.get());
        CHECK_TRUE(ruleEnemyProvider().context == newer.get());
        newer.reset();
        CHECK_TRUE(relicDefinitionProvider().context == previousRelic.context);
        CHECK_TRUE(relicDefinitionProvider().find == previousRelic.find);
        CHECK_TRUE(ruleEnemyProvider().context == previousEnemy.context);
        CHECK_TRUE(ruleEnemyProvider().load == previousEnemy.load);
    }
    std::cout << "Scoped providers restore prior live catalogs after out-of-order destruction PASS\n";
}

static void testCoopHostUsesCharacterChainData() {
    // The cooperative host must consume chainChance/maxChain from characters.json,
    // not infer a hard-coded chain rule from the character ID.
    TempContent temp;
    std::string json = readText(temp.file("characters.json"));
    replaceAfter(json, "\"id\": \"lainly\"", "\"chainChance\": 0.6", "\"chainChance\": 0.0");
    replaceAfter(json, "\"id\": \"lainly\"", "\"maxChain\": 3", "\"maxChain\": 0");
    writeText(temp.file("characters.json"), json);

    const auto source = sts::makeContentSource(temp.root.string());
    bool exercised = false;
    for (unsigned int seed = 0; seed < 64; ++seed) {
        sts::CoopBattleHost host(source);
        sts::CoopBattleInput input;
        input.battleId = 1000 + seed;
        input.seed = seed;
        input.characterIds = { "lainly", "hayek" };
        CHECK_TRUE(host.beginBattle(input).code == sts::Error::Ok);

        const auto before = host.snapshot();
        CardInstanceId defendInstance = 0;
        for (const auto& card : before.players[0].hand) {
            if (card.card == "lainly_defend") {
                defendInstance = card.instance;
                break;
            }
        }
        if (!defendInstance) continue;

        CHECK_TRUE(host.playCard(0, before.battleId, before.revision,
                                 defendInstance, std::nullopt).code == sts::Error::Ok);
        const auto after = host.snapshot();
        CHECK_TRUE(after.players[0].unit.block == 4);
        exercised = true;
    }
    CHECK_TRUE(exercised);
    std::cout << "Coop host uses JSON chainChance/maxChain instead of character-ID defaults PASS\n";
}

static void testStrictSemanticContracts() {
    // The documented exchange format is UTF-8 without a BOM.
    {
        TempContent temp;
        std::string json = readText(temp.file("cards.json"));
        json.insert(0, "\xef\xbb\xbf");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "BOM");
    }
    // Schema-known fields that are meaningless for an effect kind must be rejected.
    {
        TempContent temp;
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"kind\": \"damage\", \"value\": 6",
                     "\"kind\": \"damage\", \"value\": 6, \"status\": \"weak\"");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // Enemy behavior kind must match its stable ID.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceFirst(json, "\"id\": \"slime\",\n      \"name\": \"史莱姆\",\n      \"kind\": \"slime\"",
                     "\"id\": \"slime\",\n      \"name\": \"史莱姆\",\n      \"kind\": \"rock_beast\"");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // apply_status must explicitly declare the status it applies.
    {
        TempContent temp;
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"kind\": \"apply_status\", \"value\": 2, \"status\": \"vulnerable\"",
                     "\"kind\": \"apply_status\", \"value\": 2");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // A rock-beast-only mechanic cannot be attached to a slime.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"id\": \"slime\"", "\"pattern\": [",
                     "\"special\": { \"maxRoars\": 0 },\n      \"pattern\": [");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "wrong enemy");
    }
    // A configured base value must lie inside its declared random interval.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"id\": \"rock_beast\"", "\"damage\": 9", "\"damage\": 15");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // The roar fallback is consumed after the strength buff is exhausted,
    // so it must be a valid attack rather than another buff or an unknown action.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"roarFallback\"", "\"type\": \"attack\"",
                     "\"type\": \"buff\", \"stacks\": 2, \"status\": \"strength\"");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "roarFallback");
    }
    // Special intents must satisfy the same semantic contract as ordinary
    // pattern entries, not merely carry the expected intent kind.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"burrow\": {", "\"type\": \"burrow\", \"block\": 8",
                     "\"type\": \"burrow\", \"block\": 8, \"damage\": 4");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "burrow trigger");
    }
    // rewardExclusions may reference only known common cards/variants.
    {
        TempContent temp;
        std::string json = readText(temp.file("characters.json"));
        replaceFirst(json, "\"rewardExclusions\": [\"lainly_defend\"]",
                     "\"rewardExclusions\": [\"missing_card\"]");
        writeText(temp.file("characters.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "rewardExclusions");
    }
    // A character may not start with another character's exclusive card.
    {
        TempContent temp;
        std::string json = readText(temp.file("characters.json"));
        replaceFirst(json, "\"battle_spirit\"", "\"spark\"");
        writeText(temp.file("characters.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "another character");
    }
    // Duplicate reward exclusions are rejected instead of silently accepted.
    {
        TempContent temp;
        std::string json = readText(temp.file("characters.json"));
        replaceFirst(json, "\"rewardExclusions\": [\"strike\", \"defend\"]",
                     "\"rewardExclusions\": [\"strike\", \"strike\"]");
        writeText(temp.file("characters.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "duplicate card");
    }
    // An alias may not collide with a later relic's canonical ID.
    {
        TempContent temp;
        std::string json = readText(temp.file("relics.json"));
        replaceFirst(json, "\"aliases\": [\"embers\"]",
                     "\"aliases\": [\"veteran_gloves\"]");
        writeText(temp.file("relics.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "duplicate relic ID or alias");
    }
    // Aliases within a single relic must also be unique.
    {
        TempContent temp;
        std::string json = readText(temp.file("relics.json"));
        replaceFirst(json, "\"aliases\": [\"embers\"]",
                     "\"aliases\": [\"embers\", \"embers\"]");
        writeText(temp.file("relics.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "duplicate relic ID or alias");
    }
    // The 20 built-in cards are a required baseline, not a hard maximum.
    {
        TempContent temp;
        std::string json = readText(temp.file("cards.json"));
        const std::string marker = "\n  ],\n  \"variants\"";
        const std::size_t at = json.find(marker);
        CHECK_TRUE(at != std::string::npos);
        const std::string extra = R"(,
    {
      "id": "bonus_test_card",
      "name": "扩展测试牌",
      "description": "验证数据目录可扩展",
      "cost": 1,
      "type": "attack",
      "target": "enemy",
      "pool": "common",
      "effects": [{ "kind": "damage", "value": 2 }]
    })";
        json.insert(at, extra);
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        load(library, temp.root.string());
        CHECK_TRUE(library.findCard("bonus_test_card") != nullptr);
    }
    // An empty schema object must not be treated as a valid no-op schema.
    {
        TempContent temp;
        writeText(temp.file("cards.schema.json"), "{}");
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "schema node");
    }
    // Malformed schema constraints must be rejected before the validator reads them.
    {
        TempContent temp;
        std::string schema = readText(temp.file("cards.schema.json"));
        replaceFirst(schema, "\"minimum\": 0", "\"minimum\": \"zero\"");
        writeText(temp.file("cards.schema.json"), schema);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "minimum");
    }
    // A JSON unsigned integer outside the C++ int range must fail validation, not assert.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceFirst(json, "\"maxHp\": 17", "\"maxHp\": 4294967295");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }

    // Removing a required attack damage field must not silently turn it into zero damage.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceFirst(json, "{ \"type\": \"attack\", \"damage\": 3, \"hits\": 2 }",
                     "{ \"type\": \"attack\", \"hits\": 2 }");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // A character name must fit the 256-byte network string limit.
    {
        TempContent temp;
        std::string json = readText(temp.file("characters.json"));
        replaceFirst(json, "\"name\": \"战士·哈耶克\"",
                     "\"name\": \"" + std::string(257, 'X') + "\"");
        writeText(temp.file("characters.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // Current base energy is fixed at three; reject a value the adapter cannot execute.
    {
        TempContent temp;
        std::string json = readText(temp.file("characters.json"));
        replaceFirst(json, "\"energy\": 3,", "\"energy\": 4,");
        writeText(temp.file("characters.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // The baseline legacy alias is part of the save-compatibility contract.
    {
        TempContent temp;
        std::string json = readText(temp.file("relics.json"));
        replaceFirst(json, "\"aliases\": [\"iron_wall\"]", "\"aliases\": []");
        writeText(temp.file("relics.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // Both built-in characters must declare their reward exclusion list.
    {
        TempContent temp;
        std::string json = readText(temp.file("characters.json"));
        replaceFirst(json, ",\n      \"rewardExclusions\": [\"lainly_defend\"]", "");
        writeText(temp.file("characters.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // random_energy requires min/max and does not accept a value field.
    {
        TempContent temp;
        std::string json = readText(temp.file("relics.json"));
        replaceFirst(json, "\"type\": \"random_energy\", \"min\": 0, \"max\": 2",
                     "\"type\": \"random_energy\", \"value\": 1, \"min\": 0, \"max\": 2");
        writeText(temp.file("relics.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // All enemy intent values, including boss phase-two data, share the bounded wire domain.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"id\": \"rock_beast\"", "\"damageMax\": 13", "\"damageMax\": 1000001");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // Boss phase-two intents are independently parsed and must not bypass the cap.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"phaseTwoPattern\"", "\"damage\": 18", "\"damage\": 1000001");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "phaseTwoPattern");
    }
    // The boss stun announcement is also serialized as a network event.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"stun\"", "\"text\": \"首领进入眩晕\"",
                     "\"text\": \"" + std::string(257, 'S') + "\"");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "stun trigger");
    }
    // The roar fallback is a separate intent and must obey the same numeric cap.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"roarFallback\"", "\"damage\": 9", "\"damage\": 1000001");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    // Special mechanic text is copied into network events, so cap its UTF-8 byte length.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"burrow\"", "\"text\": \"岩甲兽准备遁地\"",
                     "\"text\": \"" + std::string(257, 'X') + "\"");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "burrow trigger");
    }
    // Enemy HP ranges must also stay inside the bounded content domain.
    {
        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceFirst(json, "\"maxHpMax\": 18", "\"maxHpMax\": 1000001");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    std::cout << "BOM, effect/relic parameter contracts, enemy identity, random bounds and reward exclusions PASS\n";
}

static void testValidationFailures() {
    TempContent temp;
    {
        writeText(temp.file("cards.json"), "{");
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"cost\": 1,", "\"cost_disabled\": 1,");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"cost\": 1", "\"cost\": \"one\"");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"id\": \"strike\"", "\"id\": \"heavy_slash\"");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"kind\": \"damage\"", "\"kind\": \"not_a_kind\"");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    temp.reset();
    {
        std::string json = readText(temp.file("characters.json"));
        replaceFirst(json, "\"battle_spirit\"", "\"missing_card\"");
        writeText(temp.file("characters.json"), json);
        CardLibrary library;
        expectFailure(library, temp.root.string());
    }
    temp.reset();
    {
        CardLibrary library;
        load(library, temp.root.string());
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"id\": \"strike\"", "\"id\": \"heavy_slash\"");
        writeText(temp.file("cards.json"), json);
        expectFailure(library, temp.root.string());
        CHECK_TRUE(library.isLoaded() && library.cards().size() == 20);
        CHECK_TRUE(library.findCard("strike") != nullptr);
    }
    // Missing data file.
    temp.reset();
    {
        std::error_code ec;
        fs::remove(temp.file("cards.json"), ec);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "cards.json");
    }
    // Missing required field: a card with no "cost".
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"cost\": 1,\n", "");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "cost");
    }
    // Invalid enemy intent: unknown intent type.
    temp.reset();
    {
        std::string json = readText(temp.file("enemies.json"));
        replaceFirst(json, "\"type\": \"debuff\", \"shieldLoss\": 6",
                     "\"type\": \"explode\", \"shieldLoss\": 6");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "enemies.json");
    }
    // An unknown status must not fall back to Strength on a Defend intent.
    temp.reset();
    {
        std::string json = readText(temp.file("enemies.json"));
        replaceFirst(json, "\"type\": \"defend\", \"block\": 8",
                     "\"type\": \"defend\", \"block\": 8, \"status\": \"freeze\"");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "enemies.json");
    }
    // Misspelled intent properties must not be silently ignored.
    temp.reset();
    {
        std::string json = readText(temp.file("enemies.json"));
        replaceFirst(json, "\"type\": \"defend\", \"block\": 8",
                     "\"type\": \"defend\", \"block\": 8, \"blcok\": 9");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "enemies.json");
    }
    // Unsigned JSON integers above INT_MAX must not pass an int-backed field
    // and then silently become the parser's fallback value.
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"cost\": 1,", "\"cost\": 4294967295,");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "cost");
    }
    // Card effect values share the bounded integer domain used by battle/network events.
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"kind\": \"damage\", \"value\": 6",
                     "\"kind\": \"damage\", \"value\": 1000001");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "cards.json");
    }
    // Character HP is bounded before a provider can expose it to the battle core.
    temp.reset();
    {
        std::string json = readText(temp.file("characters.json"));
        replaceFirst(json, "\"maxHp\": 80", "\"maxHp\": 1000001");
        writeText(temp.file("characters.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "characters.json");
    }
    // Relic magnitudes must fit the same bounded gameplay domain.
    temp.reset();
    {
        std::string json = readText(temp.file("relics.json"));
        replaceFirst(json, "\"value\": 6", "\"value\": 1000001");
        writeText(temp.file("relics.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "relics.json");
    }
    // A syntactically known but irrelevant card-effect field must not be ignored.
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"kind\": \"damage\", \"value\": 6",
                     "\"kind\": \"damage\", \"value\": 6, \"status\": \"weak\"");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "cards.json");
    }
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"kind\": \"block\", \"value\": 5",
                     "\"kind\": \"block\", \"value\": 5, \"times\": 2");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "cards.json");
    }
    // Damage repetition count is bounded in the card content contract.
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"times\": 2", "\"times\": 101");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "cards.json");
    }
    // Excessive multi-hit enemy intent must be rejected by the content contract.
    temp.reset();
    {
        std::string json = readText(temp.file("enemies.json"));
        replaceFirst(json, "\"hits\": 2", "\"hits\": 101");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "enemies.json");
    }
    // Empty special objects must not silently become ignored no-op metadata.
    temp.reset();
    {
        std::string json = readText(temp.file("enemies.json"));
        replaceFirst(json, "\"id\": \"skeleton_mage\",",
                     "\"id\": \"skeleton_mage\", \"special\": {},");
        writeText(temp.file("enemies.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "enemies.json");
    }
    // A relic ID and its legacy alias resolve to one canonical relic and cannot
    // be equipped twice under different names.
    temp.reset();
    {
        std::string json = readText(temp.file("characters.json"));
        replaceFirst(json, "\"relics\": [\"veteran_gloves\"]",
                     "\"relics\": [\"relic_iron_wall\", \"iron_wall\"]");
        writeText(temp.file("characters.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "characters.json");
    }
    // Duplicate relic ID (also collides with alias table).
    temp.reset();
    {
        std::string json = readText(temp.file("relics.json"));
        replaceFirst(json, "\"id\": \"veteran_gloves\"", "\"id\": \"relic_ember\"");
        writeText(temp.file("relics.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "relics.json");
    }
    // Out-of-range numeric value: negative card cost.
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"cost\": 1,", "\"cost\": -1,");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "cards.json");
    }
    // maxLength is enforced, not merely accepted as a schema keyword.
    {
        TempContent temp;
        std::string schema = readText(temp.file("cards.schema.json"));
        replaceFirst(schema, "\"id\": { \"type\": \"string\", \"minLength\": 1 }",
                     "\"id\": { \"type\": \"string\", \"minLength\": 1, \"maxLength\": 4 }");
        writeText(temp.file("cards.schema.json"), schema);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "maxLength");
    }
    // additionalProperties:false rejects every member even when properties is omitted.
    {
        TempContent temp;
        writeText(temp.file("cards.schema.json"),
                  R"({"type":"object","additionalProperties":false})");
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "unknown field 'cards'");
    }
    // Unknown extra field rejected by additionalProperties:false.
    temp.reset();
    {
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"pool\": \"common\"", "\"pool\": \"common\", \"hidden\": true");
        writeText(temp.file("cards.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "hidden");
    }
    std::cout << "Malformed JSON, schema errors, duplicate IDs and bad references PASS\n";
}

int main() {
    testCombatantNumericSaturation();
    testBattleNumericSaturation();
    testRuleEnemyProviderValidation();
    testSharedEnemyIntentContract();
    testOfficialCatalog();
    testRewardPoolDataDriven();
    testEnemyJsonExecution();
    testRelicJsonExecution();
    testCardEffectExecution();
    testDefaultSourceSentinel();
    testDataDrivenSentinels();
    testSpecialThresholdSentinels();
    testProviderScoping();
    testCoopHostUsesCharacterChainData();
    testStrictSemanticContracts();
    testValidationFailures();
    std::cout << "All Part B content tests passed (16 groups).\n";
    return 0;
}
