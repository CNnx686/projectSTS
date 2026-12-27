// Standalone console demo. Build separately from the Cocos2d-x project.
#include "Battle.h"
#include <iostream>
#include <sstream>
#include <charconv>
#include <string>

CardEffect makeEffect(EffectKind kind, int value, int times = 1, StatusType status = StatusType::Strength) {
    CardEffect effect;
    effect.kind = kind;
    effect.value = value;
    effect.times = times;
    effect.status = status;
    return effect;
}

Card makeCard(const std::string& id, const std::string& name, int cost, CardType type, TargetType target,
              std::vector<CardEffect> effects) {
    Card card;
    card.id = id;
    card.name = name;
    card.cost = cost;
    card.type = type;
    card.target = target;
    card.effects = std::move(effects);
    return card;
}

// Only test cards; not the official catalog or starting deck.
std::vector<Card> makeDemoDeck() {
    Card strike = makeCard("demo_strike", "Strike: 6 damage", 1, CardType::Attack, TargetType::Enemy,
                           {makeEffect(EffectKind::Damage, 6)});
    Card guard = makeCard("demo_guard", "Guard: 5 block", 1, CardType::Skill, TargetType::Self,
                          {makeEffect(EffectKind::Block, 5)});
    Card bash = makeCard("demo_bash", "Bash: 5 damage + 2 Vulnerable", 1, CardType::Attack, TargetType::Enemy,
                         {makeEffect(EffectKind::Damage, 5),
                          makeEffect(EffectKind::ApplyStatus, 2, 1, StatusType::Vulnerable)});
    Card poison =
        makeCard("demo_poison", "Poison blade: 4 damage + 3 Poison", 1, CardType::Attack, TargetType::Enemy,
                 {makeEffect(EffectKind::Damage, 4), makeEffect(EffectKind::Poison, 3)});
    Card draw = makeCard("demo_draw", "Focus: draw 2", 0, CardType::Skill, TargetType::Self,
                         {makeEffect(EffectKind::Draw, 2)});
    return {strike, strike, strike, strike, guard, guard, guard, bash, poison, draw};
}

CoreEnemyIntent attackIntent(int damage, int hits = 1) {
    CoreEnemyIntent intent;
    intent.kind = CoreIntentKind::Attack;
    intent.damage = damage;
    intent.hits = hits;
    return intent;
}

CoreEnemyIntent defendIntent(int block) {
    CoreEnemyIntent intent;
    intent.kind = CoreIntentKind::Defend;
    intent.block = block;
    return intent;
}

const char* statusName(StatusType status) {
    switch (status) {
    case StatusType::Poison:
        return "Poison";
    case StatusType::Strength:
        return "Strength";
    case StatusType::Weak:
        return "Weak";
    case StatusType::Vulnerable:
        return "Vulnerable";
    default:
        return "Unknown";
    }
}

void printUnit(const Combatant& unit) {
    std::cout << "HP " << unit.getHp() << '/' << unit.getMaxHp() << " | Block " << unit.getBlock()
              << " | Persistent block " << unit.getPersistentBlock();
    for (const auto& entry : unit.getStatuses())
        std::cout << " | " << statusName(entry.first) << ' ' << entry.second;
    if (!unit.isAlive())
        std::cout << " [DEAD]";
}

void printIntent(const CoreEnemyIntent& intent) {
    switch (intent.kind) {
    case CoreIntentKind::Attack:
        std::cout << "Attack " << intent.damage << " x " << intent.hits << " (base, before modifiers)";
        break;
    case CoreIntentKind::Defend:
        std::cout << "Defend " << intent.block;
        break;
    case CoreIntentKind::Buff:
    case CoreIntentKind::Debuff:
        std::cout << (intent.kind == CoreIntentKind::Buff ? "Buff " : "Debuff ") << statusName(intent.status)
                  << ' ' << intent.stacks;
        break;
    case CoreIntentKind::Stunned:
        std::cout << "Stunned";
        break;
    default:
        std::cout << "Unknown";
        break;
    }
}

void showBattle(const Battle& battle) {
    std::cout << "\n========== ROUND " << battle.getTurn() << " ==========\n";
    for (int i = 0; i < battle.getPlayerCount(); ++i) {
        const auto& p = battle.getPlayer(i);
        std::cout << "Player " << i + 1 << ": ";
        printUnit(p.unit);
        std::cout << " | Energy " << p.getEnergy() << '\n';
    }
    for (int i = 0; i < battle.getEnemyCount(); ++i) {
        std::cout << "Enemy " << i + 1 << ": ";
        printUnit(battle.getEnemy(i));
        const auto intent = battle.getEnemyIntent(i);
        if (intent) {
            std::cout << " | Intent: ";
            printIntent(*intent);
        }
        std::cout << '\n';
    }
    if (battle.getPhase() != BattlePhase::PlayerTurn)
        return;
    const int actor = battle.getCurrentPlayerIndex();
    const auto& deck = battle.getPlayer(actor).deck;
    std::cout << "\nPlayer " << actor + 1 << " hand:\n";
    for (const auto& instance : deck.getHand()) {
        std::cout << "  ID " << instance.instance << " | " << instance.card.name << " | cost "
                  << instance.card.cost;
        if (instance.card.target == TargetType::Enemy)
            std::cout << " | choose enemy";
        std::cout << '\n';
    }
    std::cout << "Draw: " << deck.getDrawPileCount() << " | Discard: " << deck.getDiscardPileCount()
              << " | Exhaust: " << deck.getExhaustPileCount() << '\n';
}

const char* resultMessage(PlayCardResult result) {
    switch (result) {
    case PlayCardResult::Success:
        return "Success";
    case PlayCardResult::InvalidPhase:
        return "Wrong phase";
    case PlayCardResult::InvalidPlayer:
        return "Invalid player";
    case PlayCardResult::NotYourTurn:
        return "Not your turn";
    case PlayCardResult::InvalidCard:
        return "Card ID is not in your hand";
    case PlayCardResult::NotEnoughEnergy:
        return "Not enough energy";
    case PlayCardResult::InvalidTarget:
        return "Invalid target";
    case PlayCardResult::InvalidCost:
        return "Invalid card cost";
    case PlayCardResult::UnsupportedCard:
        return "Unsupported card";
    }
    return "Unknown result";
}

// Parse the entire token, reject negative numbers, overflow and trailing junk.
template <class UInt> bool parsePositive(const std::string& token, UInt& value) {
    if (token.empty())
        return false;
    const char* first = token.data();
    const char* last = first + token.size();
    const auto result = std::from_chars(first, last, value);
    return result.ec == std::errc{} && result.ptr == last && value > 0;
}

int main(int argc, char* argv[]) {
    const bool coop = argc == 2 && std::string(argv[1]) == "--coop";
    if (argc > 1 && !coop) {
        std::cerr << "Usage: BattleDemo [--coop]\n";
        return 1;
    }
    Battle battle(42);
    // Scale each co-op enemy independently, just like the host (24 -> 44, 16 -> 29).
    const auto enemyHp = [coop](int base) { return coop ? Battle::coopEnemyHp(base).value() : base; };
    if (!battle.addPlayer(80, makeDemoDeck()) || (coop && !battle.addPlayer(65, makeDemoDeck())) ||
        !battle.addEnemy(std::make_unique<Combatant>(enemyHp(24)), {attackIntent(7), defendIntent(4)}) ||
        !battle.addEnemy(std::make_unique<Combatant>(enemyHp(16)), {attackIntent(3, 2)}) ||
        !battle.startBattle()) {
        std::cerr << "Battle initialization failed.\n";
        return 1;
    }
    std::cout << "Unto the End - core battle demo\n"
              << "Commands: p ID [enemy number], e (end turn), q (quit)\n"
              << "Enemy numbers start at 1; card IDs are instance IDs.\n";
    while (!battle.isFinished()) {
        if (battle.getPhase() == BattlePhase::EnemyTurn) {
            std::cout << "\nEnemies act...\n";
            if (!battle.resolveEnemyTurn())
                return 1;
            continue;
        }
        showBattle(battle);
        std::cout << "> " << std::flush;
        std::string line, command, token, extra;
        if (!std::getline(std::cin, line)) {
            std::cout << "\nDemo closed (no battle result).\n";
            return 0;
        }
        std::istringstream input(line);
        if (!(input >> command))
            continue;
        const int actor = battle.getCurrentPlayerIndex();
        if (command == "q" && !(input >> extra)) {
            std::cout << "Demo closed (no battle result).\n";
            return 0;
        }
        if (command == "e") {
            if (input >> extra) {
                std::cout << "Usage: e\n";
                continue;
            }
            std::cout << resultMessage(battle.endTurn(actor)) << '\n';
        } else if (command == "p") {
            CardInstanceId id = 0;
            int target = -1;
            if (!(input >> token) || !parsePositive(token, id)) {
                std::cout << "Usage: p ID [enemy number]\n";
                continue;
            }
            if (input >> token) {
                unsigned int number = 0;
                if (!parsePositive(token, number) ||
                    number > static_cast<unsigned int>(battle.getEnemyCount()) || (input >> extra)) {
                    std::cout << "Invalid enemy number or command\n";
                    continue;
                }
                target = static_cast<int>(number) - 1;
            }
            std::cout << resultMessage(battle.playCardByInstance(actor, id, target)) << '\n';
        } else
            std::cout << "Commands: p ID [enemy number], e, q\n";
    }
    showBattle(battle);
    const auto outcome = battle.getOutcome();
    if (!outcome)
        return 1;
    std::cout << "\n" << (outcome->won ? "VICTORY!" : "DEFEAT!") << '\n';
    for (std::size_t i = 0; i < outcome->playerHp.size(); ++i)
        std::cout << "Player " << i + 1 << " post-battle HP: " << outcome->playerHp[i] << '\n';
    return 0;
}
