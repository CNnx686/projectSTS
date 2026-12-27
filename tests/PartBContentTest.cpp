#include "content/CardLibrary.h"
#include "adapters/DefaultContentSource.h"
#include "adapters/BattleGameData.h"
#include "adapters/CoopBattleHost.h"

#include <cstdlib>
#include <iterator>
#include <stdexcept>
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

#define CHECK_TRUE(value)                                                                                    \
    do {                                                                                                     \
        if (!(value)) {                                                                                      \
            std::cerr << "CHECK failed at line " << __LINE__ << ": " #value "\n";                            \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (false)

static std::string readText(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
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
static void replaceAfter(std::string& text, const std::string& anchor, const std::string& from,
                         const std::string& to) {
    const std::size_t start = text.find(anchor);
    CHECK_TRUE(start != std::string::npos);
    const std::size_t at = text.find(from, start + anchor.size());
    CHECK_TRUE(at != std::string::npos);
    text.replace(at, from.size(), to);
}

struct TempContent {
    fs::path root;
    TempContent() { reset(); }
    ~TempContent() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    void reset() {
        std::error_code ec;
        if (!root.empty())
            fs::remove_all(root, ec);
        root = fs::temp_directory_path() /
               ("projectSTS-partB-" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(root);
        for (const auto& entry : fs::directory_iterator(sts::defaultContentDirectory())) {
            if (entry.path().extension() == ".json")
                fs::copy_file(entry.path(), root / entry.path().filename());
        }
    }
    fs::path file(const std::string& name) const { return root / name; }
};

static void load(CardLibrary& library, const std::string& directory) {
    std::string error;
    const bool ok = library.loadDirectory(directory, error);
    if (!ok)
        std::cerr << error << '\n';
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

static Card damageCard(int amount) {
    Card card;
    card.id = "test_strike";
    card.name = card.id;
    card.cost = 0;
    card.type = CardType::Attack;
    card.target = TargetType::Enemy;
    card.effects.push_back({EffectKind::Damage, amount, 1, StatusType::Strength, {}, 0});
    return card;
}
static Card poisonCard(bool attack = false) {
    Card card;
    card.id = attack ? "poison_blade" : "corrode";
    card.name = card.id;
    card.cost = 0;
    card.type = attack ? CardType::Attack : CardType::Skill;
    card.target = TargetType::Enemy;
    if (attack)
        card.effects.push_back({EffectKind::Damage, 4, 1, StatusType::Strength, {}, 0});
    card.effects.push_back({EffectKind::Poison, 3, 1, StatusType::Strength, {}, 0});
    return card;
}
static void nextRound(Battle& battle) {
    while (battle.getPhase() == BattlePhase::PlayerTurn)
        CHECK_TRUE(battle.endTurn(battle.getCurrentPlayerIndex()) == PlayCardResult::Success);
    if (battle.getPhase() == BattlePhase::EnemyTurn)
        CHECK_TRUE(battle.resolveEnemyTurn());
}
static int handIndex(const Battle& battle, const std::string& id) {
    const auto& hand = battle.getPlayer(0).deck.getHand();
    for (int i = 0; i < static_cast<int>(hand.size()); ++i)
        if (hand[i].card.id == id)
            return i;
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
    CHECK_TRUE(unit.getBlock() == (std::numeric_limits<int>::max)());

    unit.addPersistentBlock((std::numeric_limits<int>::max)());
    unit.addPersistentBlock(1);
    CHECK_TRUE(unit.getPersistentBlock() == (std::numeric_limits<int>::max)());

    unit.addStatus(StatusType::Poison, (std::numeric_limits<int>::max)());
    unit.addStatus(StatusType::Poison, 1);
    CHECK_TRUE(unit.getStatus(StatusType::Poison) == (std::numeric_limits<int>::max)());

    unit.addStatus(StatusType::Strength, (std::numeric_limits<int>::max)());
    unit.addStatus(StatusType::Strength, 1);
    CHECK_TRUE(unit.getStatus(StatusType::Strength) == (std::numeric_limits<int>::max)());
    unit.addStatus(StatusType::Strength, (std::numeric_limits<int>::min)());
    CHECK_TRUE(unit.getStatus(StatusType::Strength) == -1);
    unit.addStatus(StatusType::Strength, -5);
    CHECK_TRUE(unit.getStatus(StatusType::Strength) == -3);
}

static void testBattleNumericSaturation() {
    // Extreme custom multipliers must not cause an out-of-range float-to-int cast.
    Combatant attacker(10);
    Combatant defender(10);
    CHECK_TRUE(Battle::calculateDamage((std::numeric_limits<int>::max)(), attacker, defender, 1.0) ==
               (std::numeric_limits<int>::max)());
    CHECK_TRUE(Battle::calculateDamage((std::numeric_limits<int>::max)(), attacker, defender, 1.0e300) ==
               (std::numeric_limits<int>::max)());
    CHECK_TRUE(Battle::calculateDamage(-100, attacker, defender, 1.0e300) == 0);
    CHECK_TRUE(Battle::calculateDamage(10, attacker, defender, std::numeric_limits<double>::quiet_NaN()) ==
               0);

    attacker.addStatus(StatusType::Strength, 1);
    CHECK_TRUE(Battle::calculateDamage((std::numeric_limits<int>::max)(), attacker, defender, 0.5) ==
               1073741824);
    CHECK_TRUE(Battle::calculateDamage((std::numeric_limits<int>::max)(), attacker, defender) ==
               (std::numeric_limits<int>::max)());

    Card repeated = damageCard(0);
    repeated.effects[0].times = 101;
    CHECK_TRUE(!Battle::canResolveCard(repeated));
    repeated.effects[0].times = 100;
    CHECK_TRUE(Battle::canResolveCard(repeated));

    // Enemy multi-hit intents are capped to prevent unbounded per-turn work.
    Battle intentBattle(1);
    CHECK_TRUE(intentBattle.addPlayer(10, std::vector<Card>{}));
    CoreEnemyIntent excessiveHits;
    excessiveHits.kind = CoreIntentKind::Attack;
    excessiveHits.damage = 1;
    excessiveHits.hits = 101;
    CHECK_TRUE(!intentBattle.addEnemy(std::make_unique<Combatant>(10), {excessiveHits}));

    BattlePlayer player(10, std::vector<Card>{}, 1);
    player.gainEnergy((std::numeric_limits<int>::max)());
    CHECK_TRUE(player.getEnergy() == (std::numeric_limits<int>::max)());
    player.gainEnergy(1);
    CHECK_TRUE(player.getEnergy() == (std::numeric_limits<int>::max)());
}

static void testDamageLimits() {
    for (int damage : {1000000, 1000001}) {
        const bool valid = damage == 1000000;
        auto card = damageCard(damage);
        CHECK_TRUE(Battle::canResolveCard(card) == valid);
        card.effects[0].kind = EffectKind::DamageRandom;
        CHECK_TRUE(Battle::canResolveCard(card) == valid);
        card.effects[0].kind = EffectKind::ExecuteDamage;
        card.effects[0].value = 24;
        card.effects[0].lowHpDamage = damage;
        CHECK_TRUE(Battle::canResolveCard(card) == valid);

        Battle battle;
        CoreEnemyIntent attack;
        attack.kind = CoreIntentKind::Attack;
        attack.damage = damage;
        attack.hits = 100;
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(50), {attack}) == valid);
        attack.damage = 3;
        attack.damageMin = 2;
        attack.damageMax = damage;
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(50), {attack}) == valid);

        TempContent temp;
        CardLibrary library;
        const auto check = [&](const std::string& file, const std::string& oldValue,
                               const std::string& prefix) {
            const auto path = temp.file(file);
            const auto original = readText(path);
            auto json = original;
            replaceFirst(json, oldValue, prefix + std::to_string(damage));
            writeText(path, json);
            if (valid)
                load(library, temp.root.string());
            else
                expectFailureContaining(library, temp.root.string(), file);
            writeText(path, original);
        };
        check("cards.json", "\"kind\": \"damage\", \"value\": 6", "\"kind\": \"damage\", \"value\": ");
        check("cards.json", "\"kind\": \"damage_random\", \"value\": 2",
              "\"kind\": \"damage_random\", \"value\": ");
        check("cards.json", "\"lowHpDamage\": 36", "\"lowHpDamage\": ");
        check("cards.json", "\"kind\": \"add_power\", \"value\": 1, \"powerId\": \"thousand_blades\"",
              "\"kind\": \"add_power\", \"powerId\": \"thousand_blades\", \"value\": ");
        check("enemies.json", "\"damageMax\": 13", "\"damageMax\": ");
        check("enemies.json", "\"damage\": 3, \"hits\": 2", "\"hits\": 100, \"damage\": ");
    }
    std::cout << "Card, enemy and range damage upper bounds PASS\n";
}

static void testOfficialCatalog() {
    CardLibrary library;
    load(library, sts::defaultContentDirectory());
    CHECK_TRUE(library.cards().size() == 20);
    CHECK_TRUE(library.variants().size() == 1);
    CHECK_TRUE(library.characters().size() == 2);
    CHECK_TRUE(library.enemies().size() == 4);
    CHECK_TRUE(library.relics().size() == 5);

    std::set<EffectKind> kinds;
    int zeroCost = 0;
    for (const auto& definition : library.cards()) {
        if (definition.card.cost == 0)
            ++zeroCost;
        for (const auto& effect : definition.card.effects)
            kinds.insert(effect.kind);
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

static void testEnemyJsonExecution() {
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
        Battle battle(1);
        CHECK_TRUE(battle.addPlayer(500, {}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::RockBeast, 0, false, &changed));
        CHECK_TRUE(battle.startBattle());
        CHECK_TRUE(battle.getEnemyIntent(0)->damage == 21);
        std::cout << "Changed JSON range drives the real next-intent value PASS\n";
    }
    {
        CardLibrary library;
        load(library, sts::defaultContentDirectory());
        Battle battle(4);
        CHECK_TRUE(battle.addPlayer(500, {}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::Slime, 0, false, &library));
        CHECK_TRUE(battle.startBattle());
        const CoreIntentKind expected[] = {CoreIntentKind::Attack, CoreIntentKind::Attack,
                                           CoreIntentKind::Defend, CoreIntentKind::Attack,
                                           CoreIntentKind::Debuff};
        for (int i = 0; i < 5; ++i) {
            CHECK_TRUE(battle.getEnemyIntent(0)->kind == expected[i]);
            nextRound(battle);
        }
        CHECK_TRUE(battle.getEnemyIntent(0)->kind == CoreIntentKind::Attack);
        std::cout << "JSON pattern cycles and refreshes after every action PASS\n";
    }
    {
        CardLibrary library;
        load(library, sts::defaultContentDirectory());
        Battle battle(1);
        CHECK_TRUE(battle.addPlayer(500, {damageCard(27), damageCard(1)}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::RockBeast, 0, false, &library));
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
        load(library, sts::defaultContentDirectory());
        Battle battle(3);
        CHECK_TRUE(battle.addPlayer(500, {damageCard(59), damageCard(1)}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::Gatekeeper, 0, false, &library));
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
    load(library, sts::defaultContentDirectory());
    {
        Battle battle;
        CHECK_TRUE(battle.addPlayer(80, {poisonCard()}));
        CHECK_TRUE(battle.addRelic(0, "relic_poison", &library));
        CHECK_TRUE(dynamic_cast<DataRelic*>(battle.getPlayer(0).relics[0].get()) != nullptr);
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(40)));
        CHECK_TRUE(battle.startBattle());
        playById(battle, "corrode", 0);
        CHECK_TRUE(battle.getEnemy(0).getStatus(StatusType::Poison) == 4);
    }
    {
        Battle battle;
        CHECK_TRUE(battle.addPlayer(80, {}));
        CHECK_TRUE(battle.addRelic(0, "relic_ember", &library));
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(10)));
        CHECK_TRUE(battle.startBattle());
        CHECK_TRUE(battle.endTurn(0) == PlayCardResult::Success);
        CHECK_TRUE(battle.getEnemy(0).getHp() == 8);
    }
    {
        Battle battle(42);
        CHECK_TRUE(battle.addPlayer(80, {}));
        CHECK_TRUE(battle.addRelic(0, "star_poker", &library));
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(40)));
        CHECK_TRUE(battle.startBattle());
        CHECK_TRUE(battle.getPlayer(0).getEnergy() >= 3 && battle.getPlayer(0).getEnergy() <= 5);
    }
    {
        Battle battle;
        CHECK_TRUE(battle.addPlayer(80, {damageCard(6), damageCard(6)}));
        CHECK_TRUE(battle.addRelic(0, "veteran_gloves", &library));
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
        CHECK_TRUE(battle.addRelic(0, "veteran_gloves", &library));
        CHECK_TRUE(battle.addRelic(0, "relic_poison", &library));
        CHECK_TRUE(battle.addRelic(0, "relic_iron_wall", &library));
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(battle.startBattle());
        CHECK_TRUE(battle.getPlayer(0).unit.getBlock() == 6); // R-1 opening shield
        playById(battle, "poison_blade", 0);
        CHECK_TRUE(battle.getEnemy(0).getHp() == 92);
        CHECK_TRUE(battle.getEnemy(0).getStatus(StatusType::Poison) == 4);
        int glove = -1, venom = -1, sequence = 0;
        for (const auto& event : battle.getEventLog().entries()) {
            if (event.kind != CoreEventKind::RelicTriggered)
                continue;
            if (event.detail == "veteran_gloves x2.000000")
                glove = sequence;
            if (event.detail == "relic_poison")
                venom = sequence;
            ++sequence;
        }
        CHECK_TRUE(glove >= 0 && venom > glove);
    }
    std::cout << "Five JSON relics, aliases, ordering and poison/glove interaction PASS\n";
}

// #58：用正式卡表和两回合衰弱复现守门者战。固定段按次保底，随机段仍可为零。
static void checkLainlyDamage(const CardLibrary& library) {
    for (const auto* key : {"light_strike", "spark"}) {
        const Card card = library.findCard(key)->card;
        for (const int shield : {0, 1, 4}) {
            Battle battle(58);
            CHECK_TRUE(battle.addPlayer(65, 57, {card}));
            CHECK_TRUE(battle.configureChainCast(0, 1.0, 3));
            CoreEnemyIntent curse;
            curse.kind = CoreIntentKind::Debuff;
            curse.stacks = -2;
            auto enemy = std::make_unique<Combatant>(120, 31);
            enemy->addPersistentBlock(shield);
            CHECK_TRUE(battle.addEnemy(std::move(enemy), {curse}));
            CHECK_TRUE(battle.startBattle());
            nextRound(battle);
            CHECK_TRUE(battle.getPlayer(0).unit.getStatus(StatusType::Strength) == -2);
            nextRound(battle);
            CHECK_TRUE(battle.getPlayer(0).unit.getStatus(StatusType::Strength) == -3);
            playById(battle, key, 0);
            const int casts = card.id == "spark" ? 4 : 1;
            CHECK_TRUE(battle.getEnemy(0).getHp() == 31 - (std::max)(0, casts - shield));
            CHECK_TRUE(battle.getEnemy(0).getPersistentBlock() == (std::max)(0, shield - casts));
            CHECK_TRUE(battle.getPlayer(0).getEnergy() == 3 - card.cost);
            CHECK_TRUE(battle.getPlayer(0).deck.getDiscardPileCount() == 1);
            int hits = 0;
            for (const auto& e : battle.getEventLog().entries()) {
                if (e.kind != CoreEventKind::Damage)
                    continue;
                const bool fixed = hits % 2 == 0;
                CHECK_TRUE(e.value == (fixed && hits / 2 >= shield ? 1 : 0));
                CHECK_TRUE((e.detail.find("保底") != std::string::npos) == fixed);
                if (fixed && hits / 2 < shield)
                    CHECK_TRUE(e.text.find("全格挡") != std::string::npos);
                ++hits;
            }
            CHECK_TRUE(hits == 2 * casts);
        }
    }
    // 正力量仍加到两段。即使随机段掷出 0，也能获得力量加成。
    for (const auto* key : {"light_strike", "spark"}) {
        Battle battle(60);
        CHECK_TRUE(
            battle.addPlayer(65, {library.findCard("battle_spirit")->card, library.findCard(key)->card}));
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(120, 31)));
        CHECK_TRUE(battle.startBattle());
        playById(battle, "battle_spirit");
        playById(battle, key, 0);
        CHECK_TRUE(battle.getPlayer(0).unit.getStatus(StatusType::Strength) == 1);
        int hits = 0;
        for (const auto& event : battle.getEventLog().entries()) {
            if (event.kind != CoreEventKind::Damage)
                continue;
            CHECK_TRUE(hits == 0 ? event.value == 3 : event.value >= 1);
            CHECK_TRUE(event.detail.find("保底") == std::string::npos);
            ++hits;
        }
        CHECK_TRUE(hits == 2);
    }
    // 负力量的普通牌和同样的双段效果仍适用 T10。首击致死不追加随机段或连锁。
    for (const bool lethal : {false, true}) {
        Battle battle(59);
        Card card = library.findCard("spark")->card;
        if (!lethal) {
            card.id = "other";
            card.effects.back().value = 2;
        }
        CHECK_TRUE(battle.addPlayer(65, {card}));
        CHECK_TRUE(battle.configureChainCast(0, 1.0, 3));
        CoreEnemyIntent curse;
        curse.kind = CoreIntentKind::Debuff;
        curse.stacks = -2;
        CHECK_TRUE(battle.addEnemy(std::make_unique<Combatant>(1), {curse}));
        CHECK_TRUE(battle.startBattle());
        nextRound(battle);
        playById(battle, card.id, 0);
        CHECK_TRUE(battle.getEnemy(0).getHp() == (lethal ? 0 : 1));
        const auto& events = battle.getEventLog().entries();
        CHECK_TRUE(std::count_if(events.begin(), events.end(), [](const auto& e) {
                       return e.kind == CoreEventKind::Damage;
                   }) == (lethal ? 1 : 8));
    }
}

static void testCardEffectExecution() {
    CardLibrary library;
    load(library, sts::defaultContentDirectory());
    checkLainlyDamage(library);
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
        CHECK_TRUE(b.addPlayer(
            80, {card("battle_spirit"), card("break_guard"), card("light_strike"), card("heavy_slash")}));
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
    replaceFirst(json, "\"kind\": \"damage\", \"value\": 6", "\"kind\": \"damage\", \"value\": 23");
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
    const auto rangedSource = sts::makeContentSource(sts::defaultContentDirectory());
    for (unsigned seed = 0; seed < 32; ++seed) {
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
            if (enemy.name != "史莱姆")
                continue;
            CHECK_TRUE(enemy.maxHp >= 17 && enemy.maxHp <= 18);
            sawSlime = true;
        }
    }
    CHECK_TRUE(sawSlime);
    std::cout << "Production GameData preserves seeded JSON slime HP range 17-18 PASS\n";

    // The two-player host must use the same production encounter catalog and
    // preserve the JSON HP range after the documented 1.8x co-op scaling.
    bool sawCoopSlime = false;
    const auto coopSource = sts::makeDefaultContentSource();
    for (unsigned seed = 0; seed < 32; ++seed) {
        sts::CoopBattleHost host(coopSource);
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
            if (enemy.name != "史莱姆")
                continue;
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
        Battle battle(4);
        CHECK_TRUE(battle.addPlayer(500, {}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::Slime, 0, false, &library));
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
        load(official, sts::defaultContentDirectory());
        Battle before(11);
        CHECK_TRUE(before.addPlayer(500, {}));
        CHECK_TRUE(before.addRuleEnemy(CoreEnemyKind::SkeletonMage, 0, false, &official));
        CHECK_TRUE(before.startBattle());
        nextRound(before);
        nextRound(before);
        CHECK_TRUE(before.getPlayer(0).unit.getHp() == 492);

        TempContent temp;
        std::string json = readText(temp.file("enemies.json"));
        replaceAfter(json, "\"id\": \"skeleton_mage\"", "\"damage\": 8", "\"damage\": 15");
        writeText(temp.file("enemies.json"), json);
        CardLibrary changed;
        load(changed, temp.root.string());
        Battle after(11);
        CHECK_TRUE(after.addPlayer(500, {}));
        CHECK_TRUE(after.addRuleEnemy(CoreEnemyKind::SkeletonMage, 0, false, &changed));
        CHECK_TRUE(after.startBattle());
        nextRound(after);
        nextRound(after);
        CHECK_TRUE(after.getPlayer(0).unit.getHp() == 485);
        std::cout << "B changed enemy damage 8->15 changes dealt HP 492->485 PASS\n";
    }
    // C: changing one relic parameter changes its result; the other relic is unchanged.
    {
        CardLibrary official;
        load(official, sts::defaultContentDirectory());
        Battle before;
        CHECK_TRUE(before.addPlayer(80, {poisonCard()}));
        CHECK_TRUE(before.addRelic(0, "relic_ember", &official));
        CHECK_TRUE(before.addRelic(0, "relic_poison", &official));
        CHECK_TRUE(before.addEnemy(std::make_unique<Combatant>(40)));
        CHECK_TRUE(before.startBattle());
        playById(before, "corrode", 0);
        CHECK_TRUE(before.getEnemy(0).getStatus(StatusType::Poison) == 4);
        CHECK_TRUE(before.endTurn(0) == PlayCardResult::Success);
        CHECK_TRUE(before.getEnemy(0).getHp() == 38);

        TempContent temp;
        std::string json = readText(temp.file("relics.json"));
        replaceFirst(json, "{ \"type\": \"damage_all\", \"value\": 2 }",
                     "{ \"type\": \"damage_all\", \"value\": 5 }");
        writeText(temp.file("relics.json"), json);
        CardLibrary changed;
        load(changed, temp.root.string());
        Battle after;
        CHECK_TRUE(after.addPlayer(80, {poisonCard()}));
        CHECK_TRUE(after.addRelic(0, "relic_ember", &changed));
        CHECK_TRUE(after.addRelic(0, "relic_poison", &changed));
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
        replaceFirst(
            json,
            "\"trigger\": \"card_played\",\n      \"effect\": { \"type\": \"poison_bonus\", \"value\": 1 },",
            "\"trigger\": \"turn_end\",\n      \"effect\": { \"type\": \"damage_all\", \"value\": 3 },");
        writeText(temp.file("relics.json"), json);
        CardLibrary changed;
        load(changed, temp.root.string());
        Battle battle;
        CHECK_TRUE(battle.addPlayer(80, {poisonCard()}));
        CHECK_TRUE(battle.addRelic(0, "relic_poison", &changed));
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
        load(official, sts::defaultContentDirectory());
        Battle before;
        CHECK_TRUE(before.addPlayer(80, {official.findCard("defend")->card}));
        CHECK_TRUE(before.addEnemy(std::make_unique<Combatant>(100)));
        CHECK_TRUE(before.startBattle());
        playById(before, "defend");
        CHECK_TRUE(before.getPlayer(0).unit.getBlock() == 5);

        TempContent temp;
        std::string json = readText(temp.file("cards.json"));
        replaceFirst(json, "\"kind\": \"block\", \"value\": 5", "\"kind\": \"block\", \"value\": 9");
        writeText(temp.file("cards.json"), json);
        CardLibrary changed;
        load(changed, temp.root.string());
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
        const auto hayek = json.find("\"id\": \"hayek\"");
        const auto start = json.find("\"initialDeck\": [", hayek);
        const auto end = json.find(']', start);
        CHECK_TRUE(hayek != std::string::npos && start != std::string::npos && end != std::string::npos);
        auto deck = json.substr(start, end - start);
        for (const auto* id : {"strike", "defend", "battle_spirit", "break_guard", "heavy_slash"})
            replaceAll(deck, std::string("\"") + id + "\"", "\"insight\"");
        json.replace(start, end - start, deck);
        writeText(temp.file("characters.json"), json);
        auto source = sts::makeContentSource(temp.root.string());
        sts::BattleGameData data(source);
        const auto roster = data.characters();
        CHECK_TRUE(roster[0].deck.size() == 10);
        const auto lainly = source->rewardPools("lainly");
        for (const auto* excluded : {"strike", "defend"})
            CHECK_TRUE(std::find(lainly.common.begin(), lainly.common.end(), excluded) ==
                       lainly.common.end());
        int insights = 0;
        for (const auto& id : roster[0].deck)
            if (id == "insight")
                ++insights;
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
        for (const auto& card : view.hand)
            CHECK_TRUE(card.card == "insight");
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
        Battle battle(1);
        CHECK_TRUE(battle.addPlayer(500, {damageCard(9)}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::RockBeast, 0, false, &changed));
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
        Battle battle(3);
        CHECK_TRUE(battle.addPlayer(500, {damageCard(59), damageCard(31)}));
        CHECK_TRUE(battle.addRuleEnemy(CoreEnemyKind::Gatekeeper, 0, false, &changed));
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

static void testCatalogIsolation() {
    TempContent temp;
    auto enemies = readText(temp.file("enemies.json"));
    replaceAfter(enemies, "\"id\": \"gatekeeper\"", "\"damage\": 10", "\"damage\": 27");
    writeText(temp.file("enemies.json"), enemies);
    auto relics = readText(temp.file("relics.json"));
    replaceFirst(relics, "\"type\": \"block\", \"value\": 6", "\"type\": \"block\", \"value\": 11");
    writeText(temp.file("relics.json"), relics);

    const auto check = [](const std::shared_ptr<const sts::BattleContentSource>& source, int damage,
                          int shield) {
        sts::BattleGameData game(source);
        sts::BattleInput in;
        in.battleId = 1;
        in.kind = sts::NodeKind::Boss;
        in.character = game.characters().front();
        in.hp = in.character.maxHp;
        in.deck = in.character.deck;
        in.relics = {"iron_wall"};
        CHECK_TRUE(game.beginBattle(in).code == sts::Error::Ok);
        const auto view = game.battleView();
        CHECK_TRUE(view.enemies.at(0).intent->damage == damage);
        CHECK_TRUE(view.player.block == shield);
        sts::CoopBattleHost host(source);
        sts::CoopBattleInput coop;
        coop.battleId = 2;
        coop.kind = sts::NodeKind::Boss;
        coop.characterIds = {"hayek", "lainly"};
        CHECK_TRUE(host.beginBattle(coop).code == sts::Error::Ok);
        CHECK_TRUE(host.snapshot().enemies.at(0).intent->damage == damage);
    };
    for (bool destroyFirst : {true, false}) {
        auto first = sts::makeContentSource(sts::defaultContentDirectory());
        auto second = sts::makeContentSource(temp.root.string());
        check(first, 10, 6);
        check(second, 27, 11);
        if (destroyFirst) {
            first.reset();
            check(second, 27, 11);
        } else {
            second.reset();
            check(first, 10, 6);
        }
        // The standalone A factory stays usable with one remaining catalog and after both are gone.
        CHECK_TRUE(dynamic_cast<EmberRelic*>(makeRelic("embers").get()) != nullptr);
        first.reset();
        second.reset();
        CHECK_TRUE(dynamic_cast<EmberRelic*>(makeRelic("embers").get()) != nullptr);
    }
    std::cout << "Concurrent catalogs and both destruction orders PASS\n";
}

static void testIncompleteDirectories() {
    const auto saved = fs::absolute(sts::defaultContentDirectory()).string();
    const auto setDirectory = [](const std::string& path) {
#ifdef _WIN32
        CHECK_TRUE(_putenv_s("PROJECTSTS_CONTENT_DIR", path.c_str()) == 0);
#else
        CHECK_TRUE((path.empty() ? unsetenv("PROJECTSTS_CONTENT_DIR")
                                 : setenv("PROJECTSTS_CONTENT_DIR", path.c_str(), 1)) == 0);
#endif
    };
    TempContent temp;
    setDirectory(temp.root.string());
    CHECK_TRUE(sts::makeDefaultContentSource() != nullptr);
    for (const auto* file : {"cards.json", "cards.schema.json", "characters.json", "characters.schema.json",
                             "enemies.json", "enemies.schema.json", "relics.json", "relics.schema.json"}) {
        const auto backup = temp.file("backup");
        fs::rename(temp.file(file), backup);
        for (bool direct : {true, false}) {
            bool rejected = false;
            try {
                if (direct)
                    sts::makeContentSource(temp.root.string());
                else
                    sts::makeDefaultContentSource();
            } catch (const std::invalid_argument& error) {
                rejected = std::string(error.what()).find(file) != std::string::npos;
            }
            CHECK_TRUE(rejected);
        }
        fs::rename(backup, temp.file(file));
    }
    setDirectory(saved);
    CHECK_TRUE(sts::makeDefaultContentSource() != nullptr);
    std::cout << "Explicit and environment directories require all eight files PASS\n";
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
        input.characterIds = {"lainly", "hayek"};
        CHECK_TRUE(host.beginBattle(input).code == sts::Error::Ok);

        const auto before = host.snapshot();
        CardInstanceId defendInstance = 0;
        for (const auto& card : before.players[0].hand) {
            if (card.card == "lainly_defend") {
                defendInstance = card.instance;
                break;
            }
        }
        if (!defendInstance)
            continue;

        CHECK_TRUE(host.playCard(0, before.battleId, before.revision, defendInstance, std::nullopt).code ==
                   sts::Error::Ok);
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
        replaceFirst(json, "\"aliases\": [\"embers\"]", "\"aliases\": [\"embers\", \"veteran_gloves\"]");
        writeText(temp.file("relics.json"), json);
        CardLibrary library;
        expectFailureContaining(library, temp.root.string(), "duplicate relic ID or alias");
    }
    // Aliases within a single relic must also be unique.
    {
        TempContent temp;
        std::string json = readText(temp.file("relics.json"));
        replaceFirst(json, "\"aliases\": [\"embers\"]", "\"aliases\": [\"embers\", \"embers\"]");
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
        replaceFirst(json, "\"name\": \"战士·哈耶克\"", "\"name\": \"" + std::string(257, 'X') + "\"");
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
    std::cout
        << "BOM, effect/relic parameter contracts, enemy identity, random bounds and reward exclusions PASS\n";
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
    testDamageLimits();
    testOfficialCatalog();
    testRewardPoolDataDriven();
    testEnemyJsonExecution();
    testRelicJsonExecution();
    testCardEffectExecution();
    testDefaultSourceSentinel();
    testDataDrivenSentinels();
    testSpecialThresholdSentinels();
    testCatalogIsolation();
    testIncompleteDirectories();
    testCoopHostUsesCharacterChainData();
    testStrictSemanticContracts();
    testValidationFailures();
    std::cout << "All Part B content tests passed (16 groups).\n";
    return 0;
}
