#include "CardLibrary.h"

#include <json/document.h>
#include <json/error/en.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>

namespace content {
namespace {

using Json = rapidjson::Value;
using Document = rapidjson::Document;

std::string joinPath(const std::string& left, const std::string& right) {
    if (left.empty() || left == ".") return left.empty() ? right : left + "/" + right;
    const char last = left[left.size() - 1];
    return (last == '/' || last == '\\') ? left + right : left + "/" + right;
}

bool readFile(const std::string& path, std::string& bytes, std::string& error) {
    std::ifstream input(path.c_str(), std::ios::binary);
    if (!input) {
        error = path + ": cannot open file";
        return false;
    }
    input.seekg(0, std::ios::end);
    const std::streamoff length = input.tellg();
    if (length < 0 || length > 4 * 1024 * 1024) {
        error = path + ": invalid or oversized JSON file";
        return false;
    }
    input.seekg(0, std::ios::beg);
    bytes.resize(static_cast<std::size_t>(length));
    if (length && !input.read(&bytes[0], length)) {
        error = path + ": failed to read file";
        return false;
    }
    return true;
}

void lineColumn(const std::string& bytes, std::size_t offset,
                std::size_t& line, std::size_t& column) {
    line = 1;
    column = 1;
    for (std::size_t i = 0; i < offset && i < bytes.size(); ++i) {
        if (bytes[i] == '\n') { ++line; column = 1; }
        else ++column;
    }
}

bool uniqueKeys(const Json& value, const std::string& path, std::string& error) {
    if (value.IsObject()) {
        std::set<std::string> names;
        for (Json::ConstMemberIterator it = value.MemberBegin(); it != value.MemberEnd(); ++it) {
            const std::string name(it->name.GetString(), it->name.GetStringLength());
            if (!names.insert(name).second) {
                error = path + ": duplicate key '" + name + "'";
                return false;
            }
            if (!uniqueKeys(it->value, path + "." + name, error)) return false;
        }
    } else if (value.IsArray()) {
        for (rapidjson::SizeType i = 0; i < value.Size(); ++i) {
            std::ostringstream child;
            child << path << "[" << i << "]";
            if (!uniqueKeys(value[i], child.str(), error)) return false;
        }
    }
    return true;
}

bool parseFile(const std::string& path, Document& document, std::string& error) {
    std::string bytes;
    if (!readFile(path, bytes, error)) return false;
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xef &&
        static_cast<unsigned char>(bytes[1]) == 0xbb &&
        static_cast<unsigned char>(bytes[2]) == 0xbf) {
        error = path + ": UTF-8 BOM is not allowed";
        return false;
    }
    if (bytes.find('\0') != std::string::npos) {
        error = path + ": embedded NUL byte";
        return false;
    }
    document.Parse<rapidjson::kParseValidateEncodingFlag>(bytes.data(), bytes.size());
    if (document.HasParseError()) {
        std::size_t line = 1, column = 1;
        lineColumn(bytes, document.GetErrorOffset(), line, column);
        std::ostringstream message;
        message << path << ":" << line << ":" << column << ": "
                << rapidjson::GetParseError_En(document.GetParseError());
        error = message.str();
        return false;
    }
    return uniqueKeys(document, path, error);
}

bool scalarEqual(const Json& left, const Json& right) {
    if (left.IsString() && right.IsString())
        return std::string(left.GetString(), left.GetStringLength()) ==
               std::string(right.GetString(), right.GetStringLength());
    if (left.IsNumber() && right.IsNumber()) {
        if (left.IsInt64() && right.IsInt64()) return left.GetInt64() == right.GetInt64();
        if (left.IsUint64() && right.IsUint64()) return left.GetUint64() == right.GetUint64();
        return std::fabs(left.GetDouble() - right.GetDouble()) < 1e-12;
    }
    if (left.IsBool() && right.IsBool()) return left.GetBool() == right.GetBool();
    return left.IsNull() && right.IsNull();
}

bool typeMatches(const Json& value, const std::string& type) {
    if (type == "object") return value.IsObject();
    if (type == "array") return value.IsArray();
    if (type == "string") return value.IsString();
    // All parsed gameplay integers are stored in signed int fields. Accepting
    // an unsigned JSON integer above INT_MAX here would pass the schema and then
    // silently fall back to zero in integer(), changing the authored content.
    if (type == "integer") return value.IsInt();
    if (type == "number") return value.IsNumber();
    if (type == "boolean") return value.IsBool();
    if (type == "null") return value.IsNull();
    return false;
}

// Deliberately small, documented schema subset used by all four resource files.
bool validateSchema(const Json& value, const Json& schema,
                    const std::string& path, std::string& error) {
    if (!schema.IsObject()) {
        error = path + ": schema node is not an object";
        return false;
    }
    if (schema.HasMember("type")) {
        if (!schema["type"].IsString() || !typeMatches(value, schema["type"].GetString())) {
            error = path + ": expected type " + std::string(schema["type"].GetString());
            return false;
        }
    }
    if (schema.HasMember("enum")) {
        bool matched = false;
        for (rapidjson::SizeType i = 0; i < schema["enum"].Size(); ++i)
            if (scalarEqual(value, schema["enum"][i])) { matched = true; break; }
        if (!matched) {
            error = path + ": value is not in enum";
            return false;
        }
    }
    if (value.IsNumber()) {
        if (schema.HasMember("minimum") && value.GetDouble() < schema["minimum"].GetDouble()) {
            error = path + ": number is below minimum";
            return false;
        }
        if (schema.HasMember("maximum") && value.GetDouble() > schema["maximum"].GetDouble()) {
            error = path + ": number is above maximum";
            return false;
        }
    }
    if (value.IsString()) {
        const rapidjson::SizeType length = value.GetStringLength();
        if (schema.HasMember("minLength") && length < schema["minLength"].GetUint()) {
            error = path + ": string is shorter than minLength";
            return false;
        }
        if (schema.HasMember("maxLength") && length > schema["maxLength"].GetUint()) {
            error = path + ": string is longer than maxLength";
            return false;
        }
    }
    if (value.IsArray()) {
        if (schema.HasMember("minItems") && value.Size() < schema["minItems"].GetUint()) {
            error = path + ": too few array items";
            return false;
        }
        if (schema.HasMember("maxItems") && value.Size() > schema["maxItems"].GetUint()) {
            error = path + ": too many array items";
            return false;
        }
        if (schema.HasMember("items")) {
            for (rapidjson::SizeType i = 0; i < value.Size(); ++i) {
                std::ostringstream child;
                child << path << "[" << i << "]";
                if (!validateSchema(value[i], schema["items"], child.str(), error)) return false;
            }
        }
    }
    if (value.IsObject()) {
        if (schema.HasMember("required")) {
            for (rapidjson::SizeType i = 0; i < schema["required"].Size(); ++i) {
                const char* key = schema["required"][i].GetString();
                if (!value.HasMember(key)) {
                    error = path + ": missing required field '" + key + "'";
                    return false;
                }
            }
        }
        if (schema.HasMember("properties")) {
            for (Json::ConstMemberIterator it = schema["properties"].MemberBegin();
                 it != schema["properties"].MemberEnd(); ++it) {
                const char* key = it->name.GetString();
                if (value.HasMember(key) &&
                    !validateSchema(value[key], it->value, path + "." + key, error)) return false;
            }
        }
        if (schema.HasMember("additionalProperties") &&
            schema["additionalProperties"].IsBool() &&
            !schema["additionalProperties"].GetBool()) {
            for (Json::ConstMemberIterator it = value.MemberBegin(); it != value.MemberEnd(); ++it) {
                if (!schema.HasMember("properties") ||
                    !schema["properties"].HasMember(it->name)) {
                    error = path + ": unknown field '" +
                            std::string(it->name.GetString(), it->name.GetStringLength()) + "'";
                    return false;
                }
            }
        }
    }
    return true;
}

bool validSchemaNode(const Json& schema, const std::string& path, std::string& error) {
    if (!schema.IsObject() || !schema.HasMember("type") || !schema["type"].IsString()) {
        error = path + ": schema node must be an object with a string type";
        return false;
    }
    const std::string type = schema["type"].GetString();
    const bool knownType = type == "object" || type == "array" || type == "string" ||
        type == "integer" || type == "number" || type == "boolean" || type == "null";
    if (!knownType) { error = path + ": unsupported schema type '" + type + "'"; return false; }

    static const char* supported[] = {"$schema", "type", "properties", "items", "required",
        "enum", "minimum", "maximum", "minLength", "maxLength", "minItems", "maxItems",
        "additionalProperties"};
    for (Json::ConstMemberIterator it = schema.MemberBegin(); it != schema.MemberEnd(); ++it) {
        bool known = false;
        for (const char* key : supported)
            if (it->name == key) { known = true; break; }
        if (!known) {
            error = path + ": unsupported schema keyword '" + std::string(it->name.GetString()) + "'";
            return false;
        }
    }

    const bool hasProperties = schema.HasMember("properties");
    const bool hasItems = schema.HasMember("items");
    const bool hasRequired = schema.HasMember("required");
    const bool hasAdditional = schema.HasMember("additionalProperties");
    if (hasProperties && (type != "object" || !schema["properties"].IsObject())) {
        error = path + ".properties: expected object schema properties";
        return false;
    }
    if (hasItems && (type != "array" || !schema["items"].IsObject())) {
        error = path + ".items: expected an array item schema";
        return false;
    }
    if (hasRequired) {
        if (type != "object" || !schema["required"].IsArray()) {
            error = path + ".required: expected an array on an object schema";
            return false;
        }
        std::set<std::string> requiredNames;
        for (rapidjson::SizeType i = 0; i < schema["required"].Size(); ++i) {
            const Json& name = schema["required"][i];
            if (!name.IsString()) { error = path + ".required: entries must be strings"; return false; }
            const std::string key = name.GetString();
            if (!requiredNames.insert(key).second) {
                error = path + ".required: duplicate field '" + key + "'";
                return false;
            }
            if (hasProperties && !schema["properties"].HasMember(name)) {
                error = path + ".required: field '" + key + "' has no declared property";
                return false;
            }
        }
    }
    if (hasAdditional && (type != "object" || !schema["additionalProperties"].IsBool())) {
        error = path + ".additionalProperties: only boolean values on objects are supported";
        return false;
    }
    if (hasProperties) {
        for (Json::ConstMemberIterator it = schema["properties"].MemberBegin();
             it != schema["properties"].MemberEnd(); ++it) {
            if (!validSchemaNode(it->value, path + ".properties." + it->name.GetString(), error))
                return false;
        }
    }
    if (hasItems && !validSchemaNode(schema["items"], path + ".items", error)) return false;

    if (schema.HasMember("enum")) {
        const Json& values = schema["enum"];
        if (!values.IsArray() || values.Empty()) {
            error = path + ".enum: expected a non-empty array";
            return false;
        }
        for (rapidjson::SizeType i = 0; i < values.Size(); ++i) {
            if (values[i].IsArray() || values[i].IsObject()) {
                error = path + ".enum: only scalar values are supported";
                return false;
            }
            if ((type == "string" && !values[i].IsString()) ||
                ((type == "integer" || type == "number") && !values[i].IsNumber()) ||
                (type == "boolean" && !values[i].IsBool()) ||
                (type == "null" && !values[i].IsNull())) {
                error = path + ".enum: value does not match schema type";
                return false;
            }
        }
    }

    const char* numericKeys[] = {"minimum", "maximum"};
    for (const char* key : numericKeys) {
        if (schema.HasMember(key) && ((type != "integer" && type != "number") ||
                                      !schema[key].IsNumber())) {
            error = path + "." + key + ": expected numeric constraint on a numeric type";
            return false;
        }
    }
    if (schema.HasMember("minimum") && schema.HasMember("maximum") &&
        schema["minimum"].GetDouble() > schema["maximum"].GetDouble()) {
        error = path + ": minimum exceeds maximum";
        return false;
    }

    const char* stringKeys[] = {"minLength", "maxLength"};
    for (const char* key : stringKeys) {
        if (schema.HasMember(key) && (type != "string" || !schema[key].IsUint())) {
            error = path + "." + key + ": expected unsigned constraint on a string type";
            return false;
        }
    }
    if (schema.HasMember("minLength") && schema.HasMember("maxLength") &&
        schema["minLength"].GetUint() > schema["maxLength"].GetUint()) {
        error = path + ": minLength exceeds maxLength";
        return false;
    }

    const char* arrayKeys[] = {"minItems", "maxItems"};
    for (const char* key : arrayKeys) {
        if (schema.HasMember(key) && (type != "array" || !schema[key].IsUint())) {
            error = path + "." + key + ": expected unsigned constraint on an array type";
            return false;
        }
    }
    if (schema.HasMember("minItems") && schema.HasMember("maxItems") &&
        schema["minItems"].GetUint() > schema["maxItems"].GetUint()) {
        error = path + ": minItems exceeds maxItems";
        return false;
    }
    return true;
}
bool loadValidated(const std::string& directory, const std::string& stem,
                   Document& document, std::string& error) {
    const std::string dataPath = joinPath(directory, stem + ".json");
    const std::string schemaPath = joinPath(directory, stem + ".schema.json");
    Document schema;
    if (!parseFile(dataPath, document, error) || !parseFile(schemaPath, schema, error)) return false;
    if (!validSchemaNode(schema, schemaPath, error)) return false;
    if (!validateSchema(document, schema, dataPath, error)) return false;
    return true;
}

std::string text(const Json& object, const char* key, const std::string& fallback = "") {
    return object.HasMember(key) && object[key].IsString() ? object[key].GetString() : fallback;
}
int integer(const Json& object, const char* key, int fallback = 0) {
    // GetInt() is only valid for IsInt() values. IsUint() also accepts
    // positive values above INT_MAX, for which GetInt() would assert.
    return object.HasMember(key) && object[key].IsInt()
        ? object[key].GetInt() : fallback;
}
double number(const Json& object, const char* key, double fallback = 0.0) {
    return object.HasMember(key) && object[key].IsNumber() ? object[key].GetDouble() : fallback;
}
std::vector<std::string> strings(const Json& array) {
    std::vector<std::string> result;
    for (rapidjson::SizeType i = 0; i < array.Size(); ++i)
        result.push_back(array[i].GetString());
    return result;
}

bool effectKind(const std::string& value, EffectKind& out) {
    if (value == "damage") out = EffectKind::Damage;
    else if (value == "block") out = EffectKind::Block;
    else if (value == "poison") out = EffectKind::Poison;
    else if (value == "draw") out = EffectKind::Draw;
    else if (value == "gain_energy") out = EffectKind::GainEnergy;
    else if (value == "apply_status") out = EffectKind::ApplyStatus;
    else if (value == "add_power") out = EffectKind::AddPower;
    else if (value == "damage_random") out = EffectKind::DamageRandom;
    else if (value == "execute_damage") out = EffectKind::ExecuteDamage;
    else return false;
    return true;
}
bool statusType(const std::string& value, StatusType& out) {
    if (value == "poison") out = StatusType::Poison;
    else if (value == "strength") out = StatusType::Strength;
    else if (value == "weak") out = StatusType::Weak;
    else if (value == "vulnerable") out = StatusType::Vulnerable;
    else return false;
    return true;
}
bool cardType(const std::string& value, CardType& out) {
    if (value == "attack") out = CardType::Attack;
    else if (value == "skill") out = CardType::Skill;
    else if (value == "power") out = CardType::Power;
    else return false;
    return true;
}
bool targetType(const std::string& value, TargetType& out) {
    if (value == "enemy") out = TargetType::Enemy;
    else if (value == "self") out = TargetType::Self;
    else if (value == "all_enemies") out = TargetType::AllEnemies;
    else if (value == "none") out = TargetType::None;
    else return false;
    return true;
}
bool intentType(const std::string& value, CoreIntentKind& out) {
    if (value == "attack") out = CoreIntentKind::Attack;
    else if (value == "defend") out = CoreIntentKind::Defend;
    else if (value == "buff") out = CoreIntentKind::Buff;
    else if (value == "debuff") out = CoreIntentKind::Debuff;
    else if (value == "burrow") out = CoreIntentKind::Burrow;
    else if (value == "stunned") out = CoreIntentKind::Stunned;
    else if (value == "unknown") out = CoreIntentKind::Unknown;
    else return false;
    return true;
}
bool enemyKind(const std::string& value, CoreEnemyKind& out) {
    if (value == "rock_beast") out = CoreEnemyKind::RockBeast;
    else if (value == "skeleton_mage") out = CoreEnemyKind::SkeletonMage;
    else if (value == "slime") out = CoreEnemyKind::Slime;
    else if (value == "gatekeeper") out = CoreEnemyKind::Gatekeeper;
    else return false;
    return true;
}
bool relicTrigger(const std::string& value, RelicTrigger& out) {
    if (value == "battle_start") out = RelicTrigger::BattleStart;
    else if (value == "turn_start") out = RelicTrigger::TurnStart;
    else if (value == "turn_end") out = RelicTrigger::TurnEnd;
    else if (value == "card_played") out = RelicTrigger::CardPlayed;
    else return false;
    return true;
}
bool relicEffect(const std::string& value, RelicEffectKind& out) {
    if (value == "block") out = RelicEffectKind::Block;
    else if (value == "poison_bonus") out = RelicEffectKind::PoisonBonus;
    else if (value == "damage_all") out = RelicEffectKind::DamageAll;
    else if (value == "first_attack_multiplier") out = RelicEffectKind::FirstAttackMultiplier;
    else if (value == "random_energy") out = RelicEffectKind::RandomEnergy;
    else return false;
    return true;
}

bool parseEffect(const Json& value, CardEffect& effect) {
    if (!effectKind(text(value, "kind"), effect.kind)) return false;

    std::set<std::string> allowed = {"kind", "value"};
    switch (effect.kind) {
    case EffectKind::Damage:
        allowed.insert("times");
        break;
    case EffectKind::ApplyStatus:
        allowed.insert("status");
        if (!value.HasMember("status")) return false;
        break;
    case EffectKind::AddPower:
        allowed.insert("powerId");
        if (!value.HasMember("powerId")) return false;
        break;
    case EffectKind::ExecuteDamage:
        allowed.insert("lowHpDamage");
        if (!value.HasMember("lowHpDamage")) return false;
        break;
    case EffectKind::Block:
    case EffectKind::Poison:
    case EffectKind::Draw:
    case EffectKind::GainEnergy:
    case EffectKind::DamageRandom:
        break;
    default:
        return false;
    }
    for (Json::ConstMemberIterator it = value.MemberBegin(); it != value.MemberEnd(); ++it) {
        const std::string key(it->name.GetString(), it->name.GetStringLength());
        if (allowed.find(key) == allowed.end()) return false;
    }

    effect.value = integer(value, "value");
    effect.times = integer(value, "times", 1);
    effect.powerId = text(value, "powerId");
    effect.lowHpDamage = integer(value, "lowHpDamage");
    if (value.HasMember("status") && !statusType(text(value, "status"), effect.status)) return false;
    return true;
}

bool enemyTarget(TargetType target) {
    return target == TargetType::Enemy || target == TargetType::AllEnemies;
}

bool validateCard(const CardDefinition& definition, std::string& error) {
    const ::Card& card = definition.card;
    if (card.id.empty() || card.name.empty() || definition.description.empty() ||
        definition.pool.empty() || card.cost < 0 || card.effects.empty()) {
        error = card.id + ": incomplete card definition";
        return false;
    }
    bool hasPower = false;
    for (std::vector<CardEffect>::const_iterator it = card.effects.begin(); it != card.effects.end(); ++it) {
        const CardEffect& effect = *it;
        switch (effect.kind) {
        case EffectKind::Damage:
            if (!enemyTarget(card.target) || effect.value < 0 || effect.times <= 0 || effect.times > 100) goto invalid;
            break;
        case EffectKind::ExecuteDamage:
            if (card.type != CardType::Attack || card.target != TargetType::Enemy ||
                effect.value <= 0 || effect.lowHpDamage < effect.value || effect.times != 1) goto invalid;
            break;
        case EffectKind::DamageRandom:
            if (!enemyTarget(card.target) || effect.value < 0 || effect.times != 1) goto invalid;
            break;
        case EffectKind::Poison:
            if (!enemyTarget(card.target) || effect.value < 0) goto invalid;
            break;
        case EffectKind::Block:
        case EffectKind::Draw:
        case EffectKind::GainEnergy:
            if (effect.value < 0) goto invalid;
            break;
        case EffectKind::ApplyStatus:
            if (effect.status == StatusType::Poison ||
                (effect.status != StatusType::Strength && effect.value < 0) ||
                (!enemyTarget(card.target) && card.target != TargetType::Self)) goto invalid;
            break;
        case EffectKind::AddPower:
            if (card.type != CardType::Power || card.target != TargetType::Self ||
                !isSupportedPower(effect.powerId, effect.value)) goto invalid;
            hasPower = true;
            break;
        default:
            goto invalid;
        }
    }
    if (card.type == CardType::Power && !hasPower) {
        error = card.id + ": power card has no AddPower effect";
        return false;
    }
    return true;
invalid:
    error = card.id + ": effect/target/parameter combination is invalid";
    return false;
}

bool parseCard(const Json& value, CardDefinition& definition, std::string& error) {
    definition.card.id = text(value, "id");
    definition.card.name = text(value, "name");
    definition.description = text(value, "description");
    definition.pool = text(value, "pool");
    definition.card.cost = integer(value, "cost");
    if (!cardType(text(value, "type"), definition.card.type) ||
        !targetType(text(value, "target"), definition.card.target)) {
        error = definition.card.id + ": unknown card type or target";
        return false;
    }
    for (rapidjson::SizeType i = 0; i < value["effects"].Size(); ++i) {
        CardEffect effect;
        if (!parseEffect(value["effects"][i], effect)) {
            error = definition.card.id + ": unknown effect or status";
            return false;
        }
        definition.card.effects.push_back(effect);
    }
    return validateCard(definition, error);
}

CoreEnemyIntent parseIntent(const Json& value) {
    CoreEnemyIntent intent;
    const std::set<std::string> allowed = {
        "type", "damage", "hits", "block", "shieldLoss", "stacks", "status",
        "strengthCap", "damageMin", "damageMax", "blockMin", "blockMax",
        "stacksMin", "stacksMax"
    };
    if (!value.IsObject()) {
        intent.kind = static_cast<CoreIntentKind>(-1);
        return intent;
    }
    for (Json::ConstMemberIterator it = value.MemberBegin(); it != value.MemberEnd(); ++it) {
        const std::string key(it->name.GetString(), it->name.GetStringLength());
        if (allowed.find(key) == allowed.end()) {
            intent.kind = static_cast<CoreIntentKind>(-1);
            return intent;
        }
    }
    if (!intentType(text(value, "type"), intent.kind))
        intent.kind = static_cast<CoreIntentKind>(-1);

    // Canonical neutral defaults match CoreEnemyIntent. Required fields are
    // checked per kind below; malformed supplied integers get an out-of-domain sentinel.
    const int malformed = -1000001;
    const auto readInt = [&](const char* key, int fallback) {
        return value.HasMember(key) ? integer(value, key, malformed) : fallback;
    };
    intent.damage = readInt("damage", 0);
    intent.hits = readInt("hits", 1);
    intent.block = readInt("block", 0);
    intent.shieldLoss = readInt("shieldLoss", 0);
    intent.stacks = readInt("stacks", 0);
    intent.strengthCap = readInt("strengthCap", 4);
    intent.damageMin = readInt("damageMin", -1);
    intent.damageMax = readInt("damageMax", -1);
    intent.blockMin = readInt("blockMin", -1);
    intent.blockMax = readInt("blockMax", -1);
    intent.stacksMin = readInt("stacksMin", -1);
    intent.stacksMax = readInt("stacksMax", -1);

    if (value.HasMember("status")) {
        if (!statusType(text(value, "status"), intent.status))
            intent.status = static_cast<StatusType>(-1);
    }

    switch (intent.kind) {
    case CoreIntentKind::Attack:
        if (!value.HasMember("damage")) intent.damage = malformed;
        break;
    case CoreIntentKind::Defend:
    case CoreIntentKind::Burrow:
        if (!value.HasMember("block")) intent.block = malformed;
        break;
    case CoreIntentKind::Buff:
        if (!value.HasMember("stacks") || !value.HasMember("status"))
            intent.stacks = malformed;
        break;
    case CoreIntentKind::Debuff:
        if (intent.shieldLoss == 0 &&
            (!value.HasMember("stacks") || !value.HasMember("status")))
            intent.stacks = malformed;
        break;
    case CoreIntentKind::Stunned:
    case CoreIntentKind::Unknown:
        break;
    default:
        break;
    }
    return intent;
}

std::vector<CoreEnemyIntent> parsePattern(const Json& array) {
    std::vector<CoreEnemyIntent> pattern;
    for (rapidjson::SizeType i = 0; i < array.Size(); ++i)
        pattern.push_back(parseIntent(array[i]));
    return pattern;
}

bool validIntent(const CoreEnemyIntent& intent) {
    // Keep every data-driven enemy value inside the same bounded domain used
    // by the cooperative wire protocol, including special/fallback intents.
    const bool validStatus = intent.status == StatusType::Strength ||
        intent.status == StatusType::Weak || intent.status == StatusType::Vulnerable ||
        intent.status == StatusType::Poison;
    if (!validStatus) return false;
    const int cap = 1000000;
    const auto bounded = [cap](int value) { return value >= -cap && value <= cap; };
    if (!bounded(intent.damage) || !bounded(intent.hits) ||
        !bounded(intent.block) || !bounded(intent.stacks) ||
        !bounded(intent.shieldLoss) || !bounded(intent.strengthCap) ||
        !bounded(intent.damageMin) || !bounded(intent.damageMax) ||
        !bounded(intent.blockMin) || !bounded(intent.blockMax) ||
        !bounded(intent.stacksMin) || !bounded(intent.stacksMax)) return false;
    if ((intent.damageMin < 0) != (intent.damageMax < 0) ||
        intent.damageMax < intent.damageMin) return false;
    if ((intent.blockMin < 0) != (intent.blockMax < 0) ||
        intent.blockMax < intent.blockMin) return false;
    if ((intent.stacksMin < 0) != (intent.stacksMax < 0) ||
        intent.stacksMax < intent.stacksMin) return false;
    if (intent.damageMin >= 0 &&
        (intent.damage < intent.damageMin || intent.damage > intent.damageMax)) return false;
    if (intent.blockMin >= 0 &&
        (intent.block < intent.blockMin || intent.block > intent.blockMax)) return false;
    // -1 is the legacy "not randomized" sentinel; a negative range such as
    // [-2, -1] is still a real range and must contain the configured base value.
    if ((intent.stacksMin != -1 || intent.stacksMax != -1) &&
        (intent.stacks < intent.stacksMin || intent.stacks > intent.stacksMax)) return false;
    switch (intent.kind) {
    case CoreIntentKind::Attack:
        return intent.damage >= 0 && intent.hits > 0 && intent.hits <= 100 && intent.shieldLoss == 0 &&
            (intent.stacks == 0 || (intent.status == StatusType::Vulnerable && intent.stacks > 0));
    case CoreIntentKind::Defend:
        return intent.block >= 0;
    case CoreIntentKind::Buff:
        return intent.status == StatusType::Strength && intent.stacks >= 0 && intent.strengthCap >= 0;
    case CoreIntentKind::Debuff:
        if (intent.shieldLoss != 0) return intent.shieldLoss > 0 && intent.stacks == 0;
        if (intent.status == StatusType::Strength) return intent.stacks <= 0;
        return (intent.status == StatusType::Weak || intent.status == StatusType::Vulnerable ||
                intent.status == StatusType::Poison) && intent.stacks >= 0;
    case CoreIntentKind::Burrow:
        return intent.block >= 0;
    case CoreIntentKind::Stunned:
    case CoreIntentKind::Unknown:
        return true;
    default:
        return false;
    }
}
bool validIntent(const CoreEnemyIntent& intent) {
    return Battle::isValidEnemyIntent(intent);
}

bool validPattern(const std::vector<CoreEnemyIntent>& pattern) {
    if (pattern.empty()) return false;
    for (std::vector<CoreEnemyIntent>::const_iterator it = pattern.begin(); it != pattern.end(); ++it)
        if (!validIntent(*it)) return false;
    return true;
}

bool hasOnlyKeys(const Json& value, const std::set<std::string>& allowed) {
    if (!value.IsObject()) return false;
    for (Json::ConstMemberIterator it = value.MemberBegin(); it != value.MemberEnd(); ++it) {
        const std::string key(it->name.GetString(), it->name.GetStringLength());
        if (allowed.find(key) == allowed.end()) return false;
    }
    return true;
}

bool parseSpecial(const Json& value, EnemyDefinition& enemy, std::string& error) {
    enemy.maxRoars = integer(value, "maxRoars");
    if (enemy.maxRoars < 0 || enemy.maxRoars > 1000000 ||
        (enemy.maxRoars > 0 && !value.HasMember("roarFallback"))) {
        error = enemy.id + ": maxRoars requires a roarFallback";
        return false;
    }
    if (value.HasMember("roarFallback")) {
        enemy.roarFallback = parseIntent(value["roarFallback"]);
        // A roar fallback replaces the exhausted strength buff with an attack.
        if (enemy.roarFallback.kind != CoreIntentKind::Attack || !validIntent(enemy.roarFallback)) {
            error = enemy.id + ": invalid roarFallback intent";
            return false;
        }
    }
    if (value.HasMember("burrow")) {
        const Json& config = value["burrow"];
        enemy.burrowAtPercent = integer(config, "hpPercent");
        enemy.burrowIntent = parseIntent(config["intent"]);
        enemy.burrowText = text(config, "text");
        if (enemy.burrowAtPercent <= 0 || enemy.burrowAtPercent > 100 ||
            enemy.burrowText.empty() || enemy.burrowText.size() > 256 ||
            enemy.burrowIntent.kind != CoreIntentKind::Burrow ||
            !validIntent(enemy.burrowIntent) ||
            !hasOnlyKeys(config["intent"], {"type", "block"})) {
            error = enemy.id + ": invalid burrow trigger";
            return false;
        }
    }
    if (value.HasMember("stun")) {
        const Json& config = value["stun"];
        enemy.stunAtPercent = integer(config, "hpPercent");
        enemy.stunIntent = parseIntent(config["intent"]);
        enemy.stunText = text(config, "text");
        if (enemy.stunAtPercent <= 0 || enemy.stunAtPercent > 100 ||
            enemy.stunText.empty() || enemy.stunText.size() > 256 ||
            enemy.stunIntent.kind != CoreIntentKind::Stunned ||
            !validIntent(enemy.stunIntent) ||
            !hasOnlyKeys(config["intent"], {"type"})) {
            error = enemy.id + ": invalid stun trigger";
            return false;
        }
    }
    if (value.HasMember("phaseTwoPattern")) {
        enemy.phaseTwoPattern = parsePattern(value["phaseTwoPattern"]);
        if (!validPattern(enemy.phaseTwoPattern)) {
            error = enemy.id + ": invalid phaseTwoPattern";
            return false;
        }
    }
    const bool hasRockMechanic = value.HasMember("maxRoars") ||
        value.HasMember("roarFallback") || value.HasMember("burrow");
    const bool hasBossMechanic = value.HasMember("stun") || value.HasMember("phaseTwoPattern");
    if ((hasRockMechanic && enemy.id != "rock_beast") ||
        (hasBossMechanic && enemy.id != "gatekeeper")) {
        error = enemy.id + ": special mechanics are assigned to the wrong enemy";
        return false;
    }
    return true;
}

bool parseEnemy(const Json& value, EnemyDefinition& enemy, std::string& error) {
    enemy.id = text(value, "id");
    enemy.name = text(value, "name");
    enemy.maxHp = integer(value, "maxHp");
    enemy.maxHpMax = integer(value, "maxHpMax");
    const std::string kindId = text(value, "kind");
    if (!enemyKind(kindId, enemy.kind) || enemy.id.empty() || kindId != enemy.id ||
        enemy.name.empty() || enemy.name.size() > 256 || enemy.maxHp <= 0 ||
        enemy.maxHp > 1000000 || enemy.maxHpMax > 1000000 ||
        (enemy.maxHpMax && enemy.maxHpMax < enemy.maxHp)) {
        error = enemy.id + ": invalid enemy identity or HP";
        return false;
    }
    enemy.pattern = parsePattern(value["pattern"]);
    if (!validPattern(enemy.pattern)) {
        error = enemy.id + ": invalid intent pattern";
        return false;
    }
    if (value.HasMember("special") && !parseSpecial(value["special"], enemy, error)) return false;
    if (enemy.id == "rock_beast" &&
        (!value.HasMember("special") || !value["special"].HasMember("maxRoars") ||
         !value["special"].HasMember("roarFallback") || !value["special"].HasMember("burrow"))) {
        error = "rock_beast: required special mechanics are missing"; return false;
    }
    if (enemy.id == "gatekeeper" &&
        (!value.HasMember("special") || !value["special"].HasMember("stun") ||
         !value["special"].HasMember("phaseTwoPattern"))) {
        error = "gatekeeper: required stun or phase-two pattern is missing"; return false;
    }
    return true;
}

bool parseRelic(const Json& value, RelicDefinition& relic, std::string& error) {
    relic.id = text(value, "id");
    relic.name = text(value, "name");
    relic.description = text(value, "description");
    if (value.HasMember("aliases")) relic.aliases = strings(value["aliases"]);
    const Json& effect = value["effect"];
    if (!relicTrigger(text(value, "trigger"), relic.trigger) ||
        !relicEffect(text(effect, "type"), relic.effect)) {
        error = relic.id + ": unknown relic trigger or effect";
        return false;
    }
    relic.value = integer(effect, "value");
    relic.min = integer(effect, "min");
    relic.max = integer(effect, "max");
    const bool randomEnergy = relic.effect == RelicEffectKind::RandomEnergy;
    if (randomEnergy) {
        if (!effect.HasMember("min") || !effect.HasMember("max") || effect.HasMember("value")) {
            error = relic.id + ": random_energy requires min/max and forbids value";
            return false;
        }
    } else if (!effect.HasMember("value") || effect.HasMember("min") || effect.HasMember("max")) {
        error = relic.id + ": relic effect requires value and forbids min/max";
        return false;
    }
    if (relic.id.empty() || relic.name.empty() || relic.description.empty()) {
        error = relic.id + ": incomplete relic definition";
        return false;
    }
    const auto hasAlias = [&](const std::string& alias) {
        return std::find(relic.aliases.begin(), relic.aliases.end(), alias) != relic.aliases.end();
    };
    if ((relic.id == "relic_iron_wall" && !hasAlias("iron_wall")) ||
        (relic.id == "relic_poison" && !hasAlias("poison_coating")) ||
        (relic.id == "relic_ember" && !hasAlias("embers"))) {
        error = relic.id + ": required legacy save alias is missing";
        return false;
    }
    switch (relic.effect) {
    case RelicEffectKind::Block:
        if (relic.trigger != RelicTrigger::BattleStart || relic.value <= 0) goto invalid;
        break;
    case RelicEffectKind::PoisonBonus:
        if (relic.trigger != RelicTrigger::CardPlayed || relic.value <= 0) goto invalid;
        break;
    case RelicEffectKind::DamageAll:
        if (relic.trigger != RelicTrigger::TurnEnd || relic.value <= 0) goto invalid;
        break;
    case RelicEffectKind::FirstAttackMultiplier:
        if (relic.trigger != RelicTrigger::CardPlayed || relic.value <= 0) goto invalid;
        break;
    case RelicEffectKind::RandomEnergy:
        if (relic.trigger != RelicTrigger::TurnStart || relic.min < 0 || relic.max < relic.min) goto invalid;
        break;
    default:
        goto invalid;
    }
    return true;
invalid:
    error = relic.id + ": trigger/effect parameters are invalid";
    return false;
}

bool duplicateId(const std::string& id, const std::set<std::string>& ids) {
    return id.empty() || ids.find(id) != ids.end();
}

bool exactOrder(const std::vector<std::string>& actual, const std::vector<std::string>& expected) {
    return actual == expected;
}
bool containsRequired(const std::vector<std::string>& actual, const std::vector<std::string>& required) {
    return std::all_of(required.begin(), required.end(), [&](const std::string& id) {
        return std::find(actual.begin(), actual.end(), id) != actual.end();
    });
}

struct ActiveCatalogRegistry {
    std::vector<const CardLibrary*> active;
    RelicDefinitionProvider baselineRelic;
    RuleEnemyProvider baselineEnemy;
    bool baselineCaptured = false;
};

ActiveCatalogRegistry& activeCatalogRegistry() {
    static ActiveCatalogRegistry registry;
    return registry;
}

} // namespace

CardLibrary::~CardLibrary() { deactivate(); }

const CardDefinition* CardLibrary::findCard(const std::string& id) const {
    for (std::vector<CardDefinition>::const_iterator it = cards_.begin(); it != cards_.end(); ++it)
        if (it->card.id == id) return &*it;
    for (std::vector<CardDefinition>::const_iterator it = variants_.begin(); it != variants_.end(); ++it)
        if (it->card.id == id) return &*it;
    return nullptr;
}
const CharacterDefinition* CardLibrary::findCharacter(const std::string& id) const {
    for (std::vector<CharacterDefinition>::const_iterator it = characters_.begin(); it != characters_.end(); ++it)
        if (it->id == id) return &*it;
    return nullptr;
}
const EnemyDefinition* CardLibrary::findEnemy(const std::string& id) const {
    for (std::vector<EnemyDefinition>::const_iterator it = enemies_.begin(); it != enemies_.end(); ++it)
        if (it->id == id) return &*it;
    return nullptr;
}
const EnemyDefinition* CardLibrary::findEnemy(CoreEnemyKind kind) const {
    for (std::vector<EnemyDefinition>::const_iterator it = enemies_.begin(); it != enemies_.end(); ++it)
        if (it->kind == kind) return &*it;
    return nullptr;
}
const RelicDefinition* CardLibrary::findRelic(const std::string& id) const {
    for (std::vector<RelicDefinition>::const_iterator it = relics_.begin(); it != relics_.end(); ++it) {
        if (it->id == id) return &*it;
        if (std::find(it->aliases.begin(), it->aliases.end(), id) != it->aliases.end()) return &*it;
    }
    return nullptr;
}

std::optional<std::string> CardLibrary::canonicalRelicId(const std::string& id) const {
    const auto* definition = findRelic(id);
    return definition ? std::optional<std::string>(definition->id) : std::nullopt;
}

const RelicDefinition* CardLibrary::relicForProvider(const void* context,
                                                     const std::string& id) {
    return static_cast<const CardLibrary*>(context)->findRelic(id);
}

bool CardLibrary::enemyForProvider(const void* context, CoreEnemyKind kind,
                                   EnemySlot& slot) {
    const CardLibrary* library = static_cast<const CardLibrary*>(context);
    const EnemyDefinition* definition = library->findEnemy(kind);
    if (!definition) return false;
    slot.unit = std::unique_ptr<Combatant>(new Combatant(definition->maxHp));
    slot.pattern = definition->pattern;
    slot.kind = definition->kind;
    slot.maxHpMax = definition->maxHpMax;
    slot.maxRoars = definition->maxRoars;
    slot.roarFallback = definition->roarFallback;
    slot.burrowAtPercent = definition->burrowAtPercent;
    slot.burrowIntent = definition->burrowIntent;
    slot.burrowText = definition->burrowText;
    slot.stunAtPercent = definition->stunAtPercent;
    slot.stunIntent = definition->stunIntent;
    slot.stunText = definition->stunText;
    slot.phaseTwoPattern = definition->phaseTwoPattern;
    return true;
}

void CardLibrary::activate() {
    if (!loaded_) return;
    auto& registry = activeCatalogRegistry();
    if (!registry.baselineCaptured) {
        registry.baselineRelic = relicDefinitionProvider();
        registry.baselineEnemy = ruleEnemyProvider();
        registry.baselineCaptured = true;
    }
    registry.active.erase(
        std::remove(registry.active.begin(), registry.active.end(), this),
        registry.active.end());
    registry.active.push_back(this);
    active_ = true;

    relicDefinitionProvider().context = this;
    relicDefinitionProvider().find = &CardLibrary::relicForProvider;
    ruleEnemyProvider().context = this;
    ruleEnemyProvider().load = &CardLibrary::enemyForProvider;
}
void CardLibrary::deactivate() {
    if (!active_) return;
    auto& registry = activeCatalogRegistry();
    registry.active.erase(
        std::remove(registry.active.begin(), registry.active.end(), this),
        registry.active.end());
    active_ = false;

    // Restore the most recently activated catalog that is still alive. This
    // also handles out-of-order destruction: an older catalog may disappear
    // while a newer catalog is still active.
    const CardLibrary* next = registry.active.empty() ? nullptr : registry.active.back();
    if (relicDefinitionProvider().context == this) {
        if (next) {
            relicDefinitionProvider().context = next;
            relicDefinitionProvider().find = &CardLibrary::relicForProvider;
        } else {
            relicDefinitionProvider() = registry.baselineRelic;
        }
    }
    if (ruleEnemyProvider().context == this) {
        if (next) {
            ruleEnemyProvider().context = next;
            ruleEnemyProvider().load = &CardLibrary::enemyForProvider;
        } else {
            ruleEnemyProvider() = registry.baselineEnemy;
        }
    }
    if (registry.active.empty()) registry.baselineCaptured = false;
}

bool CardLibrary::loadDirectory(const std::string& directory, std::string& error) {
    error.clear();
    std::vector<CardDefinition> nextCards, nextVariants;
    std::vector<CharacterDefinition> nextCharacters;
    std::vector<EnemyDefinition> nextEnemies;
    std::vector<RelicDefinition> nextRelics;

    Document cardsDocument;
    if (!loadValidated(directory, "cards", cardsDocument, error)) return false;
    std::set<std::string> cardIds;
    for (rapidjson::SizeType i = 0; i < cardsDocument["cards"].Size(); ++i) {
        CardDefinition definition;
        if (!parseCard(cardsDocument["cards"][i], definition, error)) {
            error = directory + "/cards.json: " + error;
            return false;
        }
        if (!cardIds.insert(definition.card.id).second) {
            error = directory + "/cards.json: duplicate card ID '" + definition.card.id + "'";
            return false;
        }
        nextCards.push_back(definition);
    }
    if (cardsDocument.HasMember("variants")) {
        for (rapidjson::SizeType i = 0; i < cardsDocument["variants"].Size(); ++i) {
            const Json& input = cardsDocument["variants"][i];
            const std::string baseId = text(input, "base");
            const CardDefinition* base = nullptr;
            for (std::vector<CardDefinition>::const_iterator it = nextCards.begin(); it != nextCards.end(); ++it)
                if (it->card.id == baseId) { base = &*it; break; }
            if (!base) {
                error = directory + "/cards.json: variant references unknown base '" + baseId + "'";
                return false;
            }
            CardDefinition variant = *base;
            variant.card.id = text(input, "id");
            variant.card.name = text(input, "name");
            variant.description = text(input, "description");
            variant.pool = text(input, "pool", base->pool);
            variant.card.effects.clear();
            for (rapidjson::SizeType j = 0; j < input["effects"].Size(); ++j) {
                CardEffect effect;
                if (!parseEffect(input["effects"][j], effect)) {
                    error = directory + "/cards.json: invalid variant effect";
                    return false;
                }
                variant.card.effects.push_back(effect);
            }
            if (!validateCard(variant, error)) {
                error = directory + "/cards.json: " + error;
                return false;
            }
            if (duplicateId(variant.card.id, cardIds)) {
                error = directory + "/cards.json: duplicate card/variant ID '" + variant.card.id + "'";
                return false;
            }
            cardIds.insert(variant.card.id);
            nextVariants.push_back(variant);
        }
    }

    Document charactersDocument;
    if (!loadValidated(directory, "characters", charactersDocument, error)) return false;
    std::set<std::string> characterIds;
    for (rapidjson::SizeType i = 0; i < charactersDocument["characters"].Size(); ++i) {
        const Json& input = charactersDocument["characters"][i];
        CharacterDefinition character;
        character.id = text(input, "id");
        character.name = text(input, "name");
        character.description = text(input, "description");
        character.maxHp = integer(input, "maxHp");
        character.energy = integer(input, "energy", 3);
        character.chainChance = number(input, "chainChance");
        character.maxChain = integer(input, "maxChain");
        character.initialDeck = strings(input["initialDeck"]);
        character.relics = strings(input["relics"]);
        if (!input.HasMember("rewardExclusions")) {
            error = directory + "/characters.json: " + character.id + " is missing rewardExclusions";
            return false;
        }
        character.rewardExclusions = strings(input["rewardExclusions"]);
        if (character.id.empty() || character.name.empty() || character.name.size() > 256 ||
            character.description.empty() || character.maxHp <= 0 || character.energy != 3 || character.initialDeck.empty() ||
            character.chainChance < 0.0 || character.chainChance > 1.0 ||
            character.maxChain < 0 || character.maxChain > 3 ||
            (character.chainChance > 0.0) != (character.maxChain > 0)) {
            error = directory + "/characters.json: invalid character '" + character.id + "'";
            return false;
        }
        if (!characterIds.insert(character.id).second) {
            error = directory + "/characters.json: duplicate character ID '" + character.id + "'";
            return false;
        }
        nextCharacters.push_back(character);
    }

    Document enemiesDocument;
    if (!loadValidated(directory, "enemies", enemiesDocument, error)) return false;
    std::set<std::string> enemyIds;
    for (rapidjson::SizeType i = 0; i < enemiesDocument["enemies"].Size(); ++i) {
        EnemyDefinition enemy;
        if (!parseEnemy(enemiesDocument["enemies"][i], enemy, error)) {
            error = directory + "/enemies.json: " + error;
            return false;
        }
        if (!enemyIds.insert(enemy.id).second) {
            error = directory + "/enemies.json: duplicate enemy ID '" + enemy.id + "'";
            return false;
        }
        nextEnemies.push_back(enemy);
    }

    Document relicsDocument;
    if (!loadValidated(directory, "relics", relicsDocument, error)) return false;
    std::set<std::string> relicIds;
    for (rapidjson::SizeType i = 0; i < relicsDocument["relics"].Size(); ++i) {
        RelicDefinition relic;
        if (!parseRelic(relicsDocument["relics"][i], relic, error)) {
            error = directory + "/relics.json: " + error;
            return false;
        }
        if (duplicateId(relic.id, relicIds)) {
            error = directory + "/relics.json: duplicate relic ID or alias '" + relic.id + "'";
            return false;
        }
        relicIds.insert(relic.id);
        for (std::vector<std::string>::const_iterator alias = relic.aliases.begin();
             alias != relic.aliases.end(); ++alias) {
            if (duplicateId(*alias, relicIds)) {
                error = directory + "/relics.json: duplicate relic ID or alias '" + *alias + "'";
                return false;
            }
            relicIds.insert(*alias);
        }
        nextRelics.push_back(relic);
    }

    std::vector<std::string> actualCardIds, actualVariantIds, actualCharacterIds,
        actualEnemyIds, actualRelicIds;
    for (const auto& card : nextCards) actualCardIds.push_back(card.card.id);
    for (const auto& card : nextVariants) actualVariantIds.push_back(card.card.id);
    for (const auto& character : nextCharacters) actualCharacterIds.push_back(character.id);
    for (const auto& enemy : nextEnemies) actualEnemyIds.push_back(enemy.id);
    for (const auto& relic : nextRelics) actualRelicIds.push_back(relic.id);
    if (!containsRequired(actualCardIds, {
            "strike", "heavy_slash", "double_hit", "armor_break", "poison_blade",
            "defend", "iron_wall", "insight", "weaken", "corrode", "metallicize",
            "blood_rage", "thousand_blades", "battle_spirit", "break_guard", "execute",
            "light_strike", "spark", "chain_boost", "all_in"}) ||
        !exactOrder(actualVariantIds, {"lainly_defend"}) ||
        !exactOrder(actualCharacterIds, {"hayek", "lainly"}) ||
        !exactOrder(actualEnemyIds, {"slime", "skeleton_mage", "rock_beast", "gatekeeper"}) ||
        !exactOrder(actualRelicIds, {"relic_iron_wall", "relic_poison", "relic_ember",
                                     "veteran_gloves", "star_poker"})) {
        error = directory + ": content IDs or array order do not match the v1.28 catalog";
        return false;
    }

    for (const auto& card : nextCards) {
        if (card.pool != "common" && characterIds.find(card.pool) == characterIds.end()) {
            error = directory + "/cards.json: card '" + card.card.id +
                    "' references unknown character pool '" + card.pool + "'";
            return false;
        }
    }
    for (const auto& card : nextVariants) {
        if (card.pool != "common" && characterIds.find(card.pool) == characterIds.end()) {
            error = directory + "/cards.json: variant '" + card.card.id +
                    "' references unknown character pool '" + card.pool + "'";
            return false;
        }
    }

    for (std::vector<CharacterDefinition>::const_iterator character = nextCharacters.begin();
         character != nextCharacters.end(); ++character) {
        for (std::vector<std::string>::const_iterator id = character->initialDeck.begin();
             id != character->initialDeck.end(); ++id) {
            if (cardIds.find(*id) == cardIds.end()) {
                error = directory + "/characters.json: " + character->id +
                        " references unknown card '" + *id + "'";
                return false;
            }
            const CardDefinition* selected = nullptr;
            for (const auto& card : nextCards)
                if (card.card.id == *id) selected = &card;
            for (const auto& card : nextVariants)
                if (card.card.id == *id) selected = &card;
            if (selected && selected->pool != "common" && selected->pool != character->id) {
                error = directory + "/characters.json: " + character->id +
                        " initialDeck references another character's exclusive card '" + *id + "'";
                return false;
            }
        }
        for (std::vector<std::string>::const_iterator id = character->relics.begin();
             id != character->relics.end(); ++id) {
            if (relicIds.find(*id) == relicIds.end()) {
                error = directory + "/characters.json: " + character->id +
                        " references unknown relic '" + *id + "'";
                return false;
            }
        }
        std::set<std::string> excludedIds;
        for (std::vector<std::string>::const_iterator id = character->rewardExclusions.begin();
             id != character->rewardExclusions.end(); ++id) {
            if (!excludedIds.insert(*id).second) {
                error = directory + "/characters.json: " + character->id +
                        " rewardExclusions contains duplicate card '" + *id + "'";
                return false;
            }
            const CardDefinition* excluded = nullptr;
            for (const auto& card : nextCards)
                if (card.card.id == *id) excluded = &card;
            for (const auto& card : nextVariants)
                if (card.card.id == *id) excluded = &card;
            if (!excluded || excluded->pool != "common") {
                error = directory + "/characters.json: " + character->id +
                        " rewardExclusions references a non-common or unknown card '" + *id + "'";
                return false;
            }
        }
    }

    cards_.swap(nextCards);
    variants_.swap(nextVariants);
    characters_.swap(nextCharacters);
    enemies_.swap(nextEnemies);
    relics_.swap(nextRelics);
    directory_ = directory;
    loaded_ = true;
    return true;
}

} // namespace content
